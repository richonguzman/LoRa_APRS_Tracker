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

#include <APRSPacketLib.h>
#include <RadioLib.h>
#include <logger.h>
#include <SPI.h>
#include "notification_utils.h"
#include "configuration.h"
#include "thermal_utils.h"
#include "board_pinout.h"
#include "lora_utils.h"
#include "display.h"

extern logging::Logger  logger;
extern Configuration    Config;
extern LoraType         *currentLoRaType;
extern uint8_t          loraIndex;
extern int              loraIndexSize;

bool operationDone   = true;
bool transmitFlag    = true;

#define DIFS_SLOTS      2       // Number of secuential CAD slots to consider a free channel to Tx
int     backoffMax      = 4;    // Max Backoff value (number of CAD slots to wait before Tx)
#define CAD_MAX_WAIT_MS 10000   // Max total time waiting for a free channel before Tx anyway
unsigned long cadStartTime = 0;
bool cadNoticeShown = false;
int     cadBusyCount    = 0;    // only for the log of a CAD timeout
int     cadLastError    = 0;

#if defined(HAS_SX1262)
    SX1262 radio = new Module(RADIO_CS_PIN, RADIO_DIO1_PIN, RADIO_RST_PIN, RADIO_BUSY_PIN);
#endif
#if defined(HAS_SX1268)
    #if defined(LIGHTTRACKER_PLUS_1_0)
        SPIClass loraSPI(FSPI);
        SX1268 radio = new Module(RADIO_CS_PIN, RADIO_DIO1_PIN, RADIO_RST_PIN, RADIO_BUSY_PIN, loraSPI);
    #else
        SX1268 radio = new Module(RADIO_CS_PIN, RADIO_DIO1_PIN, RADIO_RST_PIN, RADIO_BUSY_PIN);
    #endif
#endif
#if defined(HAS_SX1278)
    SX1278 radio = new Module(RADIO_CS_PIN, RADIO_BUSY_PIN, RADIO_RST_PIN);
#endif
#if defined(HAS_SX1276)
    SX1276 radio = new Module(RADIO_CS_PIN, RADIO_BUSY_PIN, RADIO_RST_PIN);
#endif
#if defined(HAS_LLCC68) //  LLCC68 supports spreading factor only in range of 5-11!
    LLCC68 radio = new Module(RADIO_CS_PIN, RADIO_DIO1_PIN, RADIO_RST_PIN, RADIO_BUSY_PIN);
#endif

#if defined(HAS_SX1278) || defined(HAS_SX1276)
    #define CHIP_MIN_POWER  2       // PA_BOOST (below 2 RadioLib switches to RFO, not wired on most modules)
    #define CHIP_MAX_POWER  20
#else                               // SX1262 / SX1268 / LLCC68
    #define CHIP_MIN_POWER  -9
    #define CHIP_MAX_POWER  22
#endif

#ifndef RADIO_MAX_POWER             // optional per board in board_pinout.h (e.g. 1W PA modules)
    #define RADIO_MAX_POWER CHIP_MAX_POWER
#endif

#ifdef TTGO_T_DECK_PRO
    extern bool loraIsOff;      // turned off in Board Settings
#endif

namespace LoRa_Utils {

    void setFlag(void) {
        operationDone = true;
    }

    int validPower(int requested) {
        const int maxPower = (RADIO_MAX_POWER < CHIP_MAX_POWER) ? RADIO_MAX_POWER : CHIP_MAX_POWER;
        int power = constrain(requested, CHIP_MIN_POWER, maxPower);
        #if defined(HAS_SX1278) || defined(HAS_SX1276)
            if (power > 17 && power < 20) power = 17;   // SX127x PA_BOOST: only 2-17 or 20
        #endif
        return power;
    }

    #if defined(RADIO_MIN_FREQ) && defined(RADIO_MAX_FREQ)     // optional per board in board_pinout.h (e.g. band filtered PA boards)
        bool isFreqOutOfRange() {
            return currentLoRaType->frequency < RADIO_MIN_FREQ || currentLoRaType->frequency > RADIO_MAX_FREQ;
        }

        void showFreqOutOfRange() {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "LoRa", "Freq %ld out of board range (%ld-%ld), Tx blocked!", currentLoRaType->frequency, (long)RADIO_MIN_FREQ, (long)RADIO_MAX_FREQ);
            String freqRange = "only " + String(RADIO_MIN_FREQ / 1000000) + "-" + String(RADIO_MAX_FREQ / 1000000) + " MHz";
            displayShow("ERROR", "Tx Freq out of range", freqRange, 2000);
        }
    #endif

    void setPower(int requested) {      // each LoRa type (F1, F2, F3, F4) has its own power
        int power = validPower(requested);
        if (power != requested) {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "LoRa", "Power adjusted: %d -> %d", requested, power);
        }
        int state = radio.setOutputPower(power);
        if (state != RADIOLIB_ERR_NONE) {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "LoRa", "setOutputPower failed! State: %d", state);    // log and keep going
        }
    }

    void applyLoRaType() {
        #ifdef TTGO_T_DECK_PRO
            if (loraIsOff) return;      // applied when it is on again
        #endif
        #ifdef HAS_EPAPER
            radio.standby();
        #endif
        float freq = (float)currentLoRaType->frequency/1000000;
        radio.setFrequency(freq);
        radio.setSpreadingFactor(currentLoRaType->spreadingFactor);
        float signalBandwidth = (float)currentLoRaType->signalBandwidth/1000;     // float division: 62500 -> 62.5
        radio.setBandwidth(signalBandwidth);
        radio.setCodingRate(currentLoRaType->codingRate4);
        setPower(currentLoRaType->power);
        #if defined(TTGO_T_BEAM_1W)
            radio.setPaRampTime(RADIOLIB_SX126X_PA_RAMP_800U);  // after setPower(): setOutputPower() resets the PA ramp time
        #endif
        #ifdef HAS_EPAPER
            wakeRadio();
        #endif
    }

    void changeFreq() {
        if(loraIndex >= (loraIndexSize - 1)) {
            loraIndex = 0;
        } else {
            loraIndex++;
        }
        currentLoRaType = &Config.loraTypes[loraIndex];
        applyLoRaType();

        String loraCountryFreq;
        switch (loraIndex) {
            case 0: loraCountryFreq = "F1"; break;
            case 1: loraCountryFreq = "F2"; break;
            case 2: loraCountryFreq = "F3"; break;
            case 3: loraCountryFreq = "F4"; break;
        }
        String currentLoRainfo = "LoRa ";
        currentLoRainfo += loraCountryFreq;
        currentLoRainfo += " / Freq: ";
        currentLoRainfo += String(currentLoRaType->frequency);
        currentLoRainfo += " / SF:";
        currentLoRainfo += String(currentLoRaType->spreadingFactor);
        currentLoRainfo += " / CR: ";
        currentLoRainfo += String(currentLoRaType->codingRate4);

        logger.log(logging::LoggerLevel::LOGGER_LEVEL_DEBUG, "LoRa", currentLoRainfo.c_str());
        displayShow("LORA FREQ>", "", "CHANGED TO: " + loraCountryFreq, "", "", "", 2000);
        #if defined(RADIO_MIN_FREQ) && defined(RADIO_MAX_FREQ)
            if (isFreqOutOfRange()) showFreqOutOfRange();
        #endif
    }

    void setup() {
        #if defined(LIGHTTRACKER_PLUS_1_0) || defined(TTGO_T_BEAM_1W) || defined(TTGO_T_BEAM_BPF)
            pinMode(RADIO_VCC_PIN,OUTPUT);
            digitalWrite(RADIO_VCC_PIN,HIGH);
        #endif
        #if defined(TTGO_T_BEAM_1W) || defined(TTGO_T_BEAM_BPF)
            pinMode(RADIO_RXEN, OUTPUT);
            digitalWrite(RADIO_RXEN, LOW);  // start setup in Tx mode
        #endif

        logger.log(logging::LoggerLevel::LOGGER_LEVEL_DEBUG, "LoRa", "Set SPI pins!");
        #if defined(LIGHTTRACKER_PLUS_1_0)
            loraSPI.begin(RADIO_SCLK_PIN, RADIO_MISO_PIN, RADIO_MOSI_PIN, RADIO_CS_PIN);
        #else
            SPI.begin(RADIO_SCLK_PIN, RADIO_MISO_PIN, RADIO_MOSI_PIN);
        #endif
        float freq = (float)currentLoRaType->frequency/1000000;
        #if defined(RADIO_HAS_XTAL)
            radio.XTAL = true;
        #endif
        int state = radio.begin(freq);
        if (state == RADIOLIB_ERR_NONE) {
            #if defined(HAS_SX1262) || defined(HAS_SX1268)
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "LoRa", "Initializing SX126X ...");
            #else
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "LoRa", "Initializing SX127X ...");
            #endif
        } else {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "LoRa", "Starting LoRa failed! State: %d", state);
            #if defined(HAS_EPAPER) || defined(HAS_SMALL_EPAPER)
                displayShow("ERROR", "LoRa module not found", "State: " + String(state), 0);
            #endif
            while (true);
        }
        #if defined(HAS_SX1262) || defined(HAS_SX1268) || defined(HAS_LLCC68)
            radio.setDio1Action(setFlag);
        #endif
        #if defined(HAS_SX1278) || defined(HAS_SX1276)
            radio.setDio0Action(setFlag, RISING);
        #endif
        radio.setSpreadingFactor(currentLoRaType->spreadingFactor);
        float signalBandwidth = (float)currentLoRaType->signalBandwidth/1000;     // float division: 62500 -> 62.5
        radio.setBandwidth(signalBandwidth);
        radio.setCodingRate(currentLoRaType->codingRate4);
        radio.setCRC(true);

        #if defined(RADIO_RXEN) && defined(RADIO_TXEN)
            radio.setRfSwitchPins(RADIO_RXEN, RADIO_TXEN);
        #endif
        #if defined(TTGO_T_BEAM_1W) || defined(TTGO_T_BEAM_BPF)
            radio.setRfSwitchPins(RADIO_RXEN, RADIOLIB_NC);
        #endif

        setPower(currentLoRaType->power);
        #if defined(HAS_SX1278) || defined(HAS_SX1276)
            radio.setCurrentLimit(120); // OCP ceiling for SX127x: ~120mA needed at +20dBm (not a fixed consumption)
        #else                           // SX1262 / SX1268 / LLCC68 (also 1W Ebyte E22 / E220 modules)
            radio.setCurrentLimit(140);
        #endif

        #if defined(HAS_SX1262) || defined(HAS_SX1268) || defined(HAS_LLCC68)
            radio.setRxBoostedGainMode(true);
        #endif

        #if defined(HAS_TCXO) && !defined(HAS_1W_LORA)
            radio.setDio2AsRfSwitch();
        #endif
        #if defined(TTGO_T_BEAM_1W)
            radio.setDio2AsRfSwitch(true);                          // DIO2 drives the 1W PA
            radio.setPaRampTime(RADIOLIB_SX126X_PA_RAMP_800U);      // PA needs >800us to settle (default 200us)
        #endif
        #ifdef HAS_TCXO
            int tcxoState = radio.setTCXO(RADIO_TCXO_VOLTAGE);
            if (tcxoState != RADIOLIB_ERR_NONE) {
                logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "LoRa", "setTCXO failed! State: %d", tcxoState);
            }
        #endif

        logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "LoRa", "LoRa init done!");
        #if defined(RADIO_MIN_FREQ) && defined(RADIO_MAX_FREQ)
            if (isFreqOutOfRange()) showFreqOutOfRange();
        #endif
    }

    bool doCAD() {      // CAD (Channel Activity Detection)
        const int state = radio.scanChannel();
        if (state == RADIOLIB_LORA_DETECTED) {
            cadBusyCount++;
        } else if (state != RADIOLIB_CHANNEL_FREE) {
            cadLastError = state;
        }
        return state != RADIOLIB_CHANNEL_FREE;      // false=channel free | true=RADIOLIB_LORA_DETECTED or CAD failed
    }

    bool doDIFS() {
        for (uint8_t i = DIFS_SLOTS; i > 0; i--) {
            if (doCAD()) return false;
        }
        return true;
    }

    bool cadTimedOut() {
        return millis() - cadStartTime > CAD_MAX_WAIT_MS;
    }

    void showCadNotice() {
        if (cadNoticeShown) return;
        cadNoticeShown = true;
        displayShow("<<< CAD >>>", "Waiting for", "free channel...", 0);
    }

    void waitForDIFS() {
        while (!doDIFS()) {
            if (cadTimedOut()) return;
            showCadNotice();
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_DEBUG, "LoRa Tx", "CAD/DIFS failed, retry...");
        }
    }

    void doBEB() {
        int backoffCounter = random(1, backoffMax + 1);
        while (backoffCounter > 0) {
            if (cadTimedOut()) return;
            if (doCAD()) {
                showCadNotice();
                waitForDIFS();  // busy channel: freeze backoff and restart DIFS
            } else {
                backoffCounter--;
            }
        }
    }

    void sendNewPacket(const String& newPacket) {
        #ifdef TTGO_T_DECK_PRO
            if (loraIsOff) {
                logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "LoRa Tx", "Not sent, LoRa is off: %s", newPacket.c_str());
                return;
            }
        #endif
        // never Tx as NOCALL: checks the header (sender and path), so packets from the phone with a valid callsign still go out
        if (APRSPacketLib::checkNocall(newPacket.substring(0, newPacket.indexOf(":")))) {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "LoRa Tx", "Not sent, callsign is NOCALL: %s", newPacket.c_str());
            displayShow("ERROR", "Tx blocked: NOCALL", "---> change it !!!", 2000);
            return;
        }
        #if defined(RADIO_MIN_FREQ) && defined(RADIO_MAX_FREQ)
            if (isFreqOutOfRange()) {     // never Tx out of band: BPF/PA would be damaged
                showFreqOutOfRange();
                return;
            }
        #endif
        if (Config.cadActive) {
            cadStartTime = millis();
            cadNoticeShown = false;
            cadBusyCount = 0;
            cadLastError = RADIOLIB_ERR_NONE;
            waitForDIFS();  // DIFS (Distributed Inter-Frame Space)
            doBEB();        // BEB  (Binary Exponential Backoff)
            if (cadTimedOut()) {
                logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "LoRa Tx", "CAD timeout (busy %d times, last error %d), transmitting anyway", cadBusyCount, cadLastError);
            }
            if (cadNoticeShown) displayShow("<<< TX >>>", "", newPacket, 0);
        }
        logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "LoRa Tx","---> %s", newPacket.c_str());
        /*logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "LoRa","Send data: %s", newPacket.c_str());
        logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "LoRa","Send data: %s", newPacket.c_str());
        logger.log(logging::LoggerLevel::LOGGER_LEVEL_DEBUG, "LoRa","Send data: %s", newPacket.c_str());*/

        if (Config.ptt.active) {
            digitalWrite(Config.ptt.io_pin, Config.ptt.reverse ? LOW : HIGH);
            delay(Config.ptt.preDelay);
        }
        if (Config.notification.ledTx) {
            #ifdef RPC_MicroTracker
                digitalWrite(Config.notification.ledTxPin, LOW);
            #else
                digitalWrite(Config.notification.ledTxPin, HIGH);
            #endif
        }
        if (Config.notification.buzzerActive && Config.notification.txBeep) NOTIFICATION_Utils::beaconTxBeep();

        #if defined(TTGO_T_BEAM_1W) || defined(TTGO_T_BEAM_BPF)
            digitalWrite(RADIO_RXEN, LOW);
        #endif
        #ifdef FAN_CTRL_PIN
            THERMAL_Utils::onTxStart();
        #endif
        int state = radio.transmit("\x3c\xff\x01" + newPacket);
        #ifdef FAN_CTRL_PIN
            THERMAL_Utils::onTxEnd();
        #endif
        transmitFlag = true;
        if (state == RADIOLIB_ERR_NONE) {
            //Serial.println(F("success!"));
        } else {
            Serial.print(F("Tx failed, code "));
            Serial.println(state);
        }

        if (Config.notification.ledTx) {
            #ifdef RPC_MicroTracker
                digitalWrite(Config.notification.ledTxPin, HIGH);
            #else
                digitalWrite(Config.notification.ledTxPin, LOW);
            #endif
        }
        if (Config.ptt.active) {
            delay(Config.ptt.postDelay);
            digitalWrite(Config.ptt.io_pin, Config.ptt.reverse ? HIGH : LOW);
        }
    }

    void wakeRadio() {
        radio.startReceive();
    }

    ReceivedLoRaPacket receiveFromSleep() {
        ReceivedLoRaPacket receivedLoraPacket;
        String packet = "";
        #if defined(TTGO_T_BEAM_1W) || defined(TTGO_T_BEAM_BPF)
            digitalWrite(RADIO_RXEN, HIGH);
        #endif
        int state = radio.readData(packet);
        if (state == RADIOLIB_ERR_NONE) {
            receivedLoraPacket.text       = packet;
            receivedLoraPacket.rssi       = radio.getRSSI();
            receivedLoraPacket.snr        = radio.getSNR();
            receivedLoraPacket.freqError  = radio.getFrequencyError();
        } else {
            //
        }
        return receivedLoraPacket;
    }

    ReceivedLoRaPacket receivePacket() {
        ReceivedLoRaPacket receivedLoraPacket;
        String packet = "";
        #ifdef TTGO_T_DECK_PRO
            if (loraIsOff) return receivedLoraPacket;
        #endif
        if (operationDone) {
            operationDone = false;
            if (transmitFlag) {
                #if defined(TTGO_T_BEAM_1W) || defined(TTGO_T_BEAM_BPF)
                    digitalWrite(RADIO_RXEN, HIGH);
                #endif
                radio.startReceive();
                transmitFlag = false;
            } else {
                int state = radio.readData(packet);
                if (state == RADIOLIB_ERR_NONE) {
                    if(!packet.isEmpty()) {
                        logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "LoRa Rx","---> %s", packet.substring(3).c_str());
                        receivedLoraPacket.text       = packet;
                        receivedLoraPacket.rssi       = radio.getRSSI();
                        receivedLoraPacket.snr        = radio.getSNR();
                        receivedLoraPacket.freqError  = radio.getFrequencyError();
                    }
                } else {
                    Serial.print(F("Rx failed, code "));   // 7 = CRC mismatch
                    Serial.println(state);
                }
            }
        }
        return receivedLoraPacket;
    }

    void sleepRadio() {
        #ifdef TTGO_T_DECK_PRO
            if (loraIsOff) return;      // already asleep
        #endif
        radio.sleep();
    }

}