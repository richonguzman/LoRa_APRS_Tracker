/* Copyright (C) 2026 Ricardo Guzman - CE2RXU
 *
 * This file is part of LoRa APRS Tracker.
 *
 * LoRa APRS Tracker is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * LoRa APRS Tracker is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with LoRa APRS Tracker. If not, see <https://www.gnu.org/licenses/>.
 */

#include "board_pinout.h"
#include "sleep_utils.h"
#include "power_utils.h"
#include "configuration.h"
#include "display.h"
#include <TinyGPS++.h>
#ifdef BOARD_WAKE_BUTTONS
    #include <driver/gpio.h>
    #include <esp_sleep.h>
    #include "menu_utils.h"
    #include "msg_utils.h"
#endif


extern Configuration    Config;
extern Beacon           *currentBeacon;
extern uint32_t         lastGPSTime;
extern uint32_t         lastTxTime;
extern uint32_t         txInterval;
extern bool             smartBeaconActive;
extern bool             gpsIsActive;
extern bool             disableGPS;
extern bool             sendUpdate;
extern TinyGPSPlus      gps;
extern HardwareSerial   gpsSerial;

#ifdef TTGO_T_DECK_PRO
    extern bool         loraIsOff;
#endif

bool gpsShouldSleep     = false;
uint32_t gpsWakeUpTime  = 0;        // 0 = not waiting for the first position

#ifdef HAS_GPS_SWITCH
    #define GPS_SWITCH_DEBOUNCE 100
    bool        gpsSwitchIsOff  = false;
    uint32_t    gpsSwitchTime   = 0;        // last time it was as expected
#endif


#ifdef BOARD_WAKE_BUTTONS
    #if defined(HAS_SX1278) || defined(HAS_SX1276)
        #define RADIO_IRQ_PIN   RADIO_BUSY_PIN      // DIO0
    #else
        #define RADIO_IRQ_PIN   RADIO_DIO1_PIN
    #endif
    #define BOARD_AWAKE_TIME    10000       // ms awake after a button or a new message
    #define BOARD_SLEEP_MAX     60000       // ms, then it checks battery and pending work
    #define LED_FLASH_ALIVE     50          // ms each time it wakes up, without new messages (as the T-Echo in LoRa_APRS_NRF52840_Tracker)
    #define LED_FLASH_MESSAGE   1000        // ms each time it wakes up, with new messages

    extern bool         bluetoothActive;
    extern bool         operationDone;
    extern bool         transmitFlag;
    extern bool         messageLed;
    extern int          menuDisplay;
    extern uint32_t     menuTime;
    #ifndef HAS_SMALL_EPAPER
        extern bool     displayState;
    #endif

    bool        boardResting        = false;
    uint32_t    boardActivityTime   = 0;
#endif


namespace SLEEP_Utils {

    bool gpsSwitchedOff() {
        #ifdef HAS_GPS_SWITCH
            return gpsSwitchIsOff;
        #else
            return false;
        #endif
    }

    bool gpsPositionIsOld() {
        return !gpsIsActive || gpsWakeUpTime != 0;
    }

    bool gpsEcoModeActive() {
        #ifndef HAS_GPS_CTRL
            return false;           // its GPS can not sleep
        #elif defined(HAS_BOARD_SLEEP)
            return currentBeacon->ecoMode == 1 || currentBeacon->ecoMode == 2;
        #else
            return currentBeacon->ecoMode == 1;
        #endif
    }

    void gpsSleep() {
        #if defined(HAS_GPS_CTRL) || defined(HAS_GPS_SWITCH)
            if (gpsIsActive) {
                POWER_Utils::deactivateGPS();
                lastGPSTime = millis();
                //
                Serial.println("GPS SLEEPING");
                //
            }
        #endif
    }

    void gpsWakeUp() {
        #if defined(HAS_GPS_CTRL) || defined(HAS_GPS_SWITCH)
            if (disableGPS) return;         // off by configuration: nothing turns it on
            if (!gpsIsActive && !gpsSwitchedOff()) {
                while (gpsSerial.available() > 0) gpsSerial.read();     // received before it was turned off: it would look like a new position
                POWER_Utils::activateGPS();
                gpsShouldSleep = false;
                gpsWakeUpTime  = max(1UL, millis());
                //
                Serial.println("GPS WAKEUP");
                //
            }
        #endif
    }

    int32_t gpsWakeUpIn() {
        // Smart Beacon: to check if the tracker moved. Fixed beacon: only when it is time to send it
        const uint32_t wakeUpTime = smartBeaconActive ? lastGPSTime + txInterval : lastTxTime + Config.nonSmartBeaconRate * 60 * 1000;
        return static_cast<int32_t>(wakeUpTime - millis());
    }

    void checkIfGPSShouldSleep() {
        if (gpsWakeUpTime != 0 && gps.location.isValid() && gps.location.age() < millis() - gpsWakeUpTime) {
            Serial.printf("GPS POSITION after %.1f s\n", (millis() - gpsWakeUpTime) / 1000.0);
            gpsWakeUpTime = 0;
        }
        #ifdef TTGO_T_DECK_PRO
            if (loraIsOff) gpsShouldSleep = false;      // GPS Eco Mode follows the beacons, and there are none
        #endif
        #ifdef HAS_GPS_CTRL
            if (gpsShouldSleep) {
                gpsSleep();
            }
        #endif
    }

    void checkGPSSwitch() {
        #ifdef HAS_GPS_SWITCH
            if (disableGPS) return;
            const bool isOff = digitalRead(GPS_SWITCH_PIN) == LOW;
            if (isOff == gpsSwitchIsOff) {
                gpsSwitchTime = millis();
            } else if (millis() - gpsSwitchTime > GPS_SWITCH_DEBOUNCE) {
                gpsSwitchIsOff = isOff;
                if (isOff) {
                    gpsSleep();
                    sendUpdate = false;
                } else {
                    gpsWakeUp();
                }
                displayShow("  GPS", "", isOff ? "      GPS OFF" : "      GPS ON", 1500);
            }
            if (gpsSwitchIsOff && sendUpdate) {         // asked with the button: it does not wait until the switch is on again
                sendUpdate = false;
                displayShow("  GPS", "      GPS OFF", " No position to send", 1500);
            }
        #endif
    }

    bool boardIsResting() {
        #ifdef BOARD_WAKE_BUTTONS
            return boardResting;
        #else
            return false;
        #endif
    }

    #ifdef BOARD_WAKE_BUTTONS
        bool lightSleep(uint32_t milliseconds) {        // LoRa keeps listening. True if it was a button or the GPS switch
            const int buttons[]     = BOARD_WAKE_BUTTONS;
            const int keepPins[]    = BOARD_KEEP_PINS;
            const int radioPins[]   = {RADIO_IRQ_PIN, RADIO_RST_PIN, RADIO_CS_PIN, RADIO_BUSY_PIN};
            const gpio_num_t irqPin = (gpio_num_t)RADIO_IRQ_PIN;

            for (int pin : buttons) {
                if (digitalRead(pin) == LOW) return true;
            }
            for (int pin : buttons)     gpio_sleep_sel_dis((gpio_num_t)pin);
            for (int pin : keepPins)    gpio_sleep_sel_dis((gpio_num_t)pin);
            for (int pin : radioPins)   gpio_sleep_sel_dis((gpio_num_t)pin);
            #ifdef HAS_GPS_SWITCH
                const gpio_num_t switchPin  = (gpio_num_t)GPS_SWITCH_PIN;
                const int switchLevel       = digitalRead(switchPin);
                gpio_sleep_sel_dis(switchPin);
            #endif

            bool userWake           = false;
            const uint32_t start    = millis();
            gpio_intr_disable(irqPin);                  // level wake up would fire the RadioLib interrupt nonstop
            if (!operationDone && digitalRead(RADIO_IRQ_PIN) == LOW) {
                const bool ledFlash = milliseconds <= LED_FLASH_MESSAGE;       // too short to log it
                if (!ledFlash) Serial.printf("BOARD SLEEPING (up to %u s)\n", (unsigned int)(milliseconds / 1000));
                Serial.flush();
                gpio_wakeup_enable(irqPin, GPIO_INTR_HIGH_LEVEL);
                for (int pin : buttons) gpio_wakeup_enable((gpio_num_t)pin, GPIO_INTR_LOW_LEVEL);
                #ifdef HAS_GPS_SWITCH
                    gpio_wakeup_enable(switchPin, switchLevel == HIGH ? GPIO_INTR_LOW_LEVEL : GPIO_INTR_HIGH_LEVEL);
                #endif
                esp_sleep_enable_gpio_wakeup();
                esp_sleep_enable_timer_wakeup(milliseconds * 1000ULL);

                esp_light_sleep_start();

                for (int pin : buttons) userWake = userWake || digitalRead(pin) == LOW;
                #ifdef HAS_GPS_SWITCH
                    userWake = userWake || digitalRead(switchPin) != switchLevel;
                    gpio_wakeup_disable(switchPin);
                    gpio_set_intr_type(switchPin, GPIO_INTR_DISABLE);
                #endif
                esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
                gpio_wakeup_disable(irqPin);
                for (int pin : buttons) {
                    gpio_wakeup_disable((gpio_num_t)pin);
                    gpio_set_intr_type((gpio_num_t)pin, GPIO_INTR_DISABLE);     // back to no interrupt: a low level one would survive ESP.restart(), pinMode() would enable it and the next press would block the CPU
                }
                if (!ledFlash) Serial.printf("BOARD WAKEUP after %.1f s: %s\n", (millis() - start) / 1000.0, digitalRead(RADIO_IRQ_PIN) == HIGH ? "LoRa" : userWake ? "button" : "timer");
            }
            gpio_set_intr_type(irqPin, GPIO_INTR_POSEDGE);
            if (digitalRead(RADIO_IRQ_PIN) == HIGH) operationDone = true;       // the rising edge happened while sleeping
            gpio_intr_enable(irqPin);
            return userWake;
        }
    #endif

    void sleepBoardIfPossible() {
        #ifdef BOARD_WAKE_BUTTONS
            static uint32_t shownTxTime = 0;
            static int knownMessages    = MSG_Utils::getNumAPRSMessages() + MSG_Utils::getNumWLNKMails();

            const int messages = MSG_Utils::getNumAPRSMessages() + MSG_Utils::getNumWLNKMails();
            if (messages != knownMessages) {
                knownMessages       = messages;
                boardActivityTime   = millis();
            }

            const bool inUse        = menuDisplay != 0 || millis() - menuTime < BOARD_AWAKE_TIME || millis() - boardActivityTime < BOARD_AWAKE_TIME;
            const bool withoutGPS   = disableGPS || gpsSwitchedOff();
            if (currentBeacon->ecoMode != 2 || inUse || (!withoutGPS && !gps.location.isValid())) {     // first position: satellites are shown until it has one
                boardResting = false;
                return;
            }
            if (!boardResting || shownTxTime != lastTxTime) {       // last refresh, and another one after each Tx
                boardResting    = true;
                shownTxTime     = lastTxTime;
                displayToggle(false);
                #ifndef HAS_SMALL_EPAPER
                    displayState = false;
                #endif
                MENU_Utils::showOnScreen();
            }

            if ((gpsIsActive && !disableGPS) || bluetoothActive || operationDone || transmitFlag || MSG_Utils::hasMessagesToSend()) return;
            int32_t sleepTime = BOARD_SLEEP_MAX;
            if (!withoutGPS) {
                sleepTime = min(sleepTime, gpsWakeUpIn() + 20);
                if (smartBeaconActive) sleepTime = min(sleepTime, (int32_t)(lastTxTime + Config.standingUpdateTime * 60 * 1000 - millis()) + 20);
            }
            if (MSG_Utils::hasAcksPending()) sleepTime = min(sleepTime, (int32_t)10000);
            if (sleepTime < 20) return;

            if (Config.notification.ledMessage) {
                bool userWake = false;
                MSG_Utils::setMessageLed(true);
                if (messageLed) {
                    userWake    = lightSleep(LED_FLASH_MESSAGE);        // it sleeps with the led on
                    sleepTime   -= LED_FLASH_MESSAGE;
                } else {
                    delay(LED_FLASH_ALIVE);
                }
                MSG_Utils::setMessageLed(false);
                if (userWake) boardActivityTime = millis();
                if (userWake || operationDone || sleepTime < 20) return;
            }
            if (lightSleep(sleepTime)) boardActivityTime = millis();
        #endif
    }

}