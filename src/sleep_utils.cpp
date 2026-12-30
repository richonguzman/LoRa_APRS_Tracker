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
        #ifdef HAS_BOARD_SLEEP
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

}