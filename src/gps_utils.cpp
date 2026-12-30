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
#include <TinyGPS++.h>
#include <SPIFFS.h>
#include "TimeLib.h"
#include "smartbeacon_utils.h"
#include "configuration.h"
#include "station_utils.h"
#include "board_pinout.h"
#include "bluetooth_utils.h"
#include "power_utils.h"
#include "sleep_utils.h"
#include "ble_utils.h"
#include "gps_utils.h"
#include "display.h"
#include "logger.h"
#ifdef THINKNODE_M5
    #include "thinknode_m5_board.h"
#endif


#ifdef GPS_BAUDRATE
    #define GPS_BAUD    GPS_BAUDRATE
#else
    #define GPS_BAUD    9600
#endif

#define GPS_BAUD_FILE           "/gps_baud.dat"
#define GPS_BAUD_PROBE_TIME_MS  1500
#define GPS_MAX_SILENCE         5000    // ms on without sending anything (it sends every second)
#define GPS_RESET_RETRY         30000   // if the reset did not work
#define NMEA_MAX_LENGTH         120     // NMEA standard is 82, some proprietary sentences are longer
const uint32_t gpsBaudRates[] = {9600, 115200, 38400, 4800, 57600};     // most common first


extern Configuration        Config;
extern HardwareSerial       gpsSerial;
extern TinyGPSPlus          gps;
extern Beacon               *currentBeacon;
extern logging::Logger      logger;
extern bool                 sendUpdate;
extern bool		            sendStandingUpdate;

extern uint32_t             txInterval;
extern double               lastTxLat;
extern double               lastTxLng;
extern double               lastTxDistance;
extern uint32_t             lastTx;
extern bool                 disableGPS;
#ifdef TTGO_T_Beam_S3_SUPREME_V3
    extern bool             gpsHasStandby;
#endif
extern bool                 gpsShouldSleep;
extern uint32_t             gpsWakeUpTime;
extern SmartBeaconValues    currentSmartBeaconValues;
extern bool                 bluetoothActive;
extern bool                 bluetoothConnected;

double      currentHeading  = 0;
double      previousHeading = 0;
float       bearing         = 0;

bool        gpsIsActive     = true;

#ifdef GPS_MODEL_CHANGES
    #define GPS_MODEL_FILE  "/gps_model.dat"
    GPSModel    gpsModel    = GPS_UNKNOWN;
#endif

String      nmeaSentence    = "";


namespace GPS_Utils {

    bool isKnownBaudRate(uint32_t baud) {
        if (baud == GPS_BAUD) return true;
        for (uint32_t knownBaud : gpsBaudRates) {
            if (knownBaud == baud) return true;
        }
        return false;
    }

    uint32_t readSavedBaudRate() {
        File file = SPIFFS.open(GPS_BAUD_FILE, "r");
        if (!file) return 0;
        uint32_t baud = file.readString().toInt();
        file.close();
        return isKnownBaudRate(baud) ? baud : 0;
    }

    void saveBaudRate(uint32_t baud) {
        File file = SPIFFS.open(GPS_BAUD_FILE, "w");
        if (!file) {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "GPS", "Could not save baud rate");
            return;
        }
        file.print(baud);
        file.close();
    }

    bool probeBaudRate(uint32_t baud) {
        gpsSerial.end();
        delay(50);
        #if defined(TTGO_T_DECK_PRO) || defined(THINKNODE_M5)
            gpsSerial.setRxBufferSize(2048);     // the e-paper refresh stops the main loop for 0.7 s
        #endif
        gpsSerial.begin(baud, SERIAL_8N1, GPS_TX, GPS_RX);
        uint32_t validSentences = gps.passedChecksum();
        uint32_t probeStart     = millis();
        while (millis() - probeStart < GPS_BAUD_PROBE_TIME_MS) {
            while (gpsSerial.available() > 0) gps.encode(gpsSerial.read());
            if (gps.passedChecksum() > validSentences) return true;   // NMEA with valid checksum
            delay(10);
        }
        return false;
    }

    uint32_t detectBaudRate() {
        uint32_t savedBaud = readSavedBaudRate();

        uint32_t candidates[2 + sizeof(gpsBaudRates) / sizeof(gpsBaudRates[0])];
        size_t   count = 0;
        auto addCandidate = [&](uint32_t baud) {
            if (baud == 0) return;
            for (size_t i = 0; i < count; i++) {
                if (candidates[i] == baud) return;
            }
            candidates[count++] = baud;
        };
        addCandidate(savedBaud);                                // saved first, then board default, then common ones
        addCandidate(GPS_BAUD);
        for (uint32_t baud : gpsBaudRates) addCandidate(baud);

        for (size_t i = 0; i < count; i++) {
            if (i == 1) displayShow("GPS", "Searching", "baud rate...", 0);
            bool found = probeBaudRate(candidates[i]);
            if (!found && i == 0) found = probeBaudRate(candidates[i]);    // retry first one: GPS may be slow to start
            if (found) {
                if (candidates[i] != savedBaud) saveBaudRate(candidates[i]);
                return candidates[i];
            }
        }
        return 0;
    }

    #ifdef GPS_MODEL_CHANGES
        bool answersAsL76K() {              // asks for its firmware version
            gpsSerial.print("$PCAS06,0*1B\r\n");
            String line = "";
            const uint32_t start = millis();
            while (millis() - start < 500) {
                if (gpsSerial.available() == 0) {
                    delay(5);
                    continue;
                }
                const char c = gpsSerial.read();
                if (c == '$') line = "";
                if (line.length() < 30) line += c;
                if (line.startsWith("$GPTXT,01,01,02,SW=")) return true;
            }
            return false;
        }

        bool answersAsUbloxM10() {          // UBX-MON-VER: 30 bytes of software version + 10 of hardware version ("000A0000" = M10)
            const uint8_t question[]    = {0xB5, 0x62, 0x0A, 0x04, 0x00, 0x00, 0x0E, 0x34};
            const uint8_t header[]      = {0xB5, 0x62, 0x0A, 0x04};
            gpsSerial.write(question, sizeof(question));
            char hardware[5]    = "";
            uint16_t position   = 0;        // in the answer
            uint16_t length     = 0;
            uint8_t sumA = 0, sumB = 0;
            const uint32_t start = millis();
            while (millis() - start < 1000) {
                if (gpsSerial.available() == 0) {
                    delay(5);
                    continue;
                }
                const uint8_t c = gpsSerial.read();
                if (position < sizeof(header) && c != header[position]) {
                    position = c == header[0] ? 1 : 0;
                    continue;
                }
                if (position == sizeof(header) + 2 + length && length > 0) {        // checksum of class, id, length and payload
                    if (c != sumA) return false;
                    position++;
                    continue;
                }
                if (position == sizeof(header) + 3 + length && length > 0) return c == sumB && strcmp(hardware, "000A") == 0;
                if (position == 2) sumA = sumB = 0;
                if (position >= 2) {
                    sumA += c;
                    sumB += sumA;
                }
                if (position == 4) length = c;
                if (position == 5) length |= c << 8;
                if (position == 5 && (length < 40 || length > 1000)) {
                    position    = 0;
                    length      = 0;
                    continue;
                }
                if (position >= 36 && position < 40) hardware[position - 36] = c;
                position++;
            }
            return false;
        }

        // only what the GPS answers is saved: if it does not answer, it is asked again the next time
        void identifyModel(bool sameGPS) {
            if (sameGPS) {
                File file = SPIFFS.open(GPS_MODEL_FILE, "r");
                if (file) {
                    const int saved = file.readString().toInt();
                    file.close();
                    if (saved == GPS_L76K || saved == GPS_UBLOX_M10) gpsModel = static_cast<GPSModel>(saved);
                }
            }
            const bool isSaved = gpsModel != GPS_UNKNOWN;
            for (int i = 0; i < 2 && gpsModel == GPS_UNKNOWN; i++) {
                if (answersAsL76K()) {
                    gpsModel = GPS_L76K;
                } else if (answersAsUbloxM10()) {
                    gpsModel = GPS_UBLOX_M10;
                }
            }
            if (!isSaved && gpsModel != GPS_UNKNOWN) {
                File file = SPIFFS.open(GPS_MODEL_FILE, "w");
                if (file) {
                    file.print(static_cast<int>(gpsModel));
                    file.close();
                }
            }
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "GPS", "Model: %s%s", gpsModel == GPS_L76K ? "L76K" : gpsModel == GPS_UBLOX_M10 ? "u-blox M10" : "unknown", isSaved ? " (saved)" : "");
        }
    #endif

    void setup() {
        if (disableGPS) {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "Main", "GPS disabled");
            #ifdef TTGO_T_BEAM_1W
                pinMode(GPS_WAKEUP, OUTPUT);
                POWER_Utils::deactivateGPS();       // standby
            #endif
            #ifdef THINKNODE_M5
                POWER_Utils::deactivateGPS();       // v1.0: standby, v2.0: it stays on
            #endif
            #ifdef GPS_VCC
                digitalWrite(GPS_VCC, !GPS_VCC_ON);
                pinMode(GPS_VCC, OUTPUT);
                gpsIsActive = false;
            #endif
            return;
        }
        #ifdef TTGO_T_BEAM_1W
            pinMode(GPS_WAKEUP, OUTPUT);
            POWER_Utils::activateGPS();
        #endif
        #ifdef GPS_VCC
            pinMode(GPS_VCC, OUTPUT);
            POWER_Utils::activateGPS();
            delay(200);
        #endif

        #ifdef GPS_MODEL_CHANGES
            const uint32_t savedBaud = readSavedBaudRate();
        #endif
        uint32_t detectedBaud = detectBaudRate();
        #ifdef THINKNODE_M5
            if (detectedBaud == 0 && digitalRead(GPS_SWITCH_PIN) == HIGH) {     // with the switch off there is nothing to reset
                logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "GPS", "No NMEA data found: reset and try again");
                ThinkNodeM5_Board::gpsBegin();
                detectedBaud = detectBaudRate();
            }
        #endif
        if (detectedBaud != 0) {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "GPS", "Baud rate detected: %u", detectedBaud);
        } else {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "GPS", "No NMEA data found, using default baud rate: %u", GPS_BAUD);
            gpsSerial.end();
            delay(50);
            #if defined(TTGO_T_DECK_PRO) || defined(THINKNODE_M5)
                gpsSerial.setRxBufferSize(2048);     // the e-paper refresh stops the main loop for 0.7 s
            #endif
            gpsSerial.begin(GPS_BAUD, SERIAL_8N1, GPS_TX, GPS_RX);
        }
        #ifdef GPS_MODEL_CHANGES
            if (detectedBaud != 0) identifyModel(detectedBaud == savedBaud);
        #endif
        #ifdef TTGO_T_Beam_S3_SUPREME_V3
            if (gpsModel == GPS_L76K) {     // it sleeps with its pin, the other one is turned off
                pinMode(GPS_WAKEUP, OUTPUT);
                digitalWrite(GPS_WAKEUP, HIGH);
                gpsHasStandby = true;
            }
        #endif
    }

    void calculateDistanceCourse(const String& callsign, double checkpointLatitude, double checkPointLongitude) {
        double distanceKm = TinyGPSPlus::distanceBetween(gps.location.lat(), gps.location.lng(), checkpointLatitude, checkPointLongitude) / 1000.0;
        double courseTo   = TinyGPSPlus::courseTo(gps.location.lat(), gps.location.lng(), checkpointLatitude, checkPointLongitude);
        STATION_Utils::deleteListenedStationsByTime();
        STATION_Utils::orderListenedStationsByDistance(callsign, distanceKm, courseTo);
    }

    void sendNMEAToPhone(const String& sentence) {
        if (Config.bluetooth.useBLE) {
            BLE_Utils::sendNMEAToPhone(sentence);
        } else {
            #ifdef HAS_BT_CLASSIC
                BLUETOOTH_Utils::sendNMEAToPhone(sentence);
            #endif
        }
    }

    void forwardNMEAChar(char c) {
        if (c == '$') {                                                 // start of a new sentence
            nmeaSentence = "$";
            return;
        }
        if (nmeaSentence.isEmpty() || c == '\r') return;               // wait for '$' / drop CR
        if (c == '\n') {                                                // sentence complete
            sendNMEAToPhone(nmeaSentence);
            nmeaSentence = "";
            return;
        }
        if (nmeaSentence.length() >= NMEA_MAX_LENGTH) {                 // garbage protection
            nmeaSentence = "";
            return;
        }
        nmeaSentence += c;
    }

    void getData() {
        if (disableGPS) return;
        bool forwardNMEA = Config.bluetooth.sendNMEA && bluetoothActive && bluetoothConnected;
        if (!forwardNMEA && !nmeaSentence.isEmpty()) nmeaSentence = "";   // avoid sending a partial sentence after reconnect
        while (gpsSerial.available() > 0) {
            char c = gpsSerial.read();
            gps.encode(c);
            if (forwardNMEA) forwardNMEAChar(c);
        }
    }

    void setDateFromData() {
        if (!gps.time.isValid() || !gps.time.isUpdated()) return;       // only a new time: after GPS Eco Mode the last one is minutes old
        if (gps.date.isValid() && gps.date.year() >= 2026 && gps.date.year() < 2080) {
            setTime(gps.time.hour(), gps.time.minute(), gps.time.second(), gps.date.day(), gps.date.month(), gps.date.year());
        } else {
            #ifdef T5S3_EPAPER
                if (year() >= 2026) return;         // already set from the RTC: do not mix it with a GPS that has no date yet
            #endif
            setTime(gps.time.hour(), gps.time.minute(), gps.time.second(), day(), month(), year());   // time only, date not received yet
        }
    }

    void calculateDistanceTraveled() {
        currentHeading  = gps.course.deg();
        lastTxDistance  = TinyGPSPlus::distanceBetween(gps.location.lat(), gps.location.lng(), lastTxLat, lastTxLng);
        if (lastTx >= txInterval) {
            if (lastTxDistance > currentSmartBeaconValues.minTxDist) {
                sendUpdate = true;
                sendStandingUpdate = false;
            } else {
                if (SLEEP_Utils::gpsEcoModeActive()) {
                    //
                    Serial.print("minTxDistance not achieved : ");
                    Serial.println(lastTxDistance);
                    //
                    gpsShouldSleep = true;
                }
            }
        }
    }

    void calculateHeadingDelta(int speed) {
        int TurnMinAngle;
        double headingDelta = fabs(previousHeading - currentHeading);
        if (headingDelta > 180.0) headingDelta = 360.0 - headingDelta;     // shortest angle: 355 -> 5 is 10 deg, not 350
        if (lastTx > currentSmartBeaconValues.minDeltaBeacon * 1000) {
            if (speed == 0) {
                TurnMinAngle = currentSmartBeaconValues.turnMinDeg + (currentSmartBeaconValues.turnSlope/(speed + 1));
            } else {
                TurnMinAngle = currentSmartBeaconValues.turnMinDeg + (currentSmartBeaconValues.turnSlope/speed);
            }
            if (headingDelta > TurnMinAngle && lastTxDistance > currentSmartBeaconValues.minTxDist) {
                sendUpdate = true;
                sendStandingUpdate = false;
            }
        }
    }

    void checkStartUpFrames() {
        if (disableGPS) return;
        if ((millis() - gpsWakeUpTime > 10000 && gps.charsProcessed() < 10)) {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "GPS",
                        "No GPS frames detected! Try to reset the GPS Chip with this "
                        "firmware: https://github.com/richonguzman/TTGO_T_BEAM_GPS_RESET");
            displayShow("ERROR", "No GPS frames!", "Reset the GPS Chip", 2000);
        }
    }

    #ifdef THINKNODE_M5
        void resetIfSilent() {
            if (disableGPS || thinkNodeM5v2) return;        // v2.0: not tested yet
            static uint32_t lastChars       = 0;
            static uint32_t lastCharsTime   = millis();
            static uint32_t maxSilence      = GPS_MAX_SILENCE;

            if (gps.charsProcessed() != lastChars) {        // without a fix it also sends frames
                lastChars       = gps.charsProcessed();
                lastCharsTime   = millis();
                maxSilence      = GPS_MAX_SILENCE;
                return;
            }
            uint32_t silence = millis() - lastCharsTime;
            if (gpsWakeUpTime != 0) silence = min(silence, (uint32_t)(millis() - gpsWakeUpTime));    // it was sleeping before
            if (silence < maxSilence || digitalRead(GPS_SWITCH_PIN) == LOW) return;

            logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "GPS", "No data for %u s: reset", silence / 1000);
            ThinkNodeM5_Board::gpsBegin();
            lastCharsTime   = millis();
            maxSilence      = GPS_RESET_RETRY;
        }
    #endif

    String getHumanBearing(const String& left, const String& center, const String& right) {
        String bearing = ">.";
        bearing += left;
        for (int i = 0; i < 9; i++) {
            bearing += ".";
        }
        bearing += "(";
        bearing += center;
        bearing += ").....";
        if (right.length() == 1 && center.length() != 2) bearing += ".";
        bearing += right;
        bearing += ".<";
        return bearing;
    }

    String getCardinalDirection(float course) {
        if (gps.speed.kmph() > 0.5) bearing = course;

        if (bearing >= 354.375 || bearing < 5.625)    return ">.NW.....(N).....NE.<"; // N
        if (bearing >= 5.625 && bearing < 16.875)     return ">.......N.|.....NE..<";
        if (bearing >= 16.875 && bearing < 28.125)    return ">.....N...|...NE....<"; // NEN
        if (bearing >= 28.125 && bearing < 39.375)    return ">...N.....|.NE......<";
        if (bearing >= 39.375 && bearing < 50.625)    return ">.N......(NE).....E.<"; // NE
        if (bearing >= 50.625 && bearing < 61.875)    return ">.......NE|.....E...<";
        if (bearing >= 61.875 && bearing < 73.125)    return ">.....NE..|...E.....<"; // ENE
        if (bearing >= 73.125 && bearing < 84.375)    return ">...NE....|.E.......<";
        if (bearing >= 84.375 && bearing < 95.625)    return ">.NE.....(E).....SE.<"; // E
        if (bearing >= 95.625 && bearing < 106.875)   return ">.......E.|.....SE..<";
        if (bearing >= 106.875 && bearing < 118.125)  return ">.....E...|...SE....<"; // ESE
        if (bearing >= 118.125 && bearing < 129.375)  return ">...E.....|.SE......<";
        if (bearing >= 129.375 && bearing < 140.625)  return ">.E......(SE).....S.<"; // SE
        if (bearing >= 140.625 && bearing < 151.875)  return ">.......SE|.....S...<";
        if (bearing >= 151.875 && bearing < 163.125)  return ">.....SE..|...S.....<"; // SES
        if (bearing >= 163.125 && bearing < 174.375)  return ">...SE....|.S.......<";
        if (bearing >= 174.375 && bearing < 185.625)  return ">.SE.....(S).....SW.<"; // S
        if (bearing >= 185.625 && bearing < 196.875)  return ">.......S.|.....SW..<";
        if (bearing >= 196.875 && bearing < 208.125)  return ">.....S...|...SW....<"; // SWS
        if (bearing >= 208.125 && bearing < 219.375)  return ">...S.....|.SW......<";
        if (bearing >= 219.375 && bearing < 230.625)  return ">.S......(SW).....W.<"; // SW
        if (bearing >= 230.625 && bearing < 241.875)  return ">.......SW|.....W...<";
        if (bearing >= 241.875 && bearing < 253.125)  return ">.....SW..|...W.....<"; // WSW
        if (bearing >= 253.125 && bearing < 264.375)  return ">...SW....|.W.......<";
        if (bearing >= 264.375 && bearing < 275.625)  return ">.SW.....(W).....NW.<"; // W
        if (bearing >= 275.625 && bearing < 286.875)  return ">.......W.|.....NW..<";
        if (bearing >= 286.875 && bearing < 298.125)  return ">.....W...|...NW....<"; // WNW
        if (bearing >= 298.125 && bearing < 309.375)  return ">...W.....|.NW......<";
        if (bearing >= 309.375 && bearing < 320.625)  return ">.W......(NW).....N.<"; // NW
        if (bearing >= 320.625 && bearing < 331.875)  return ">.......NW|.....N...<";
        if (bearing >= 331.875 && bearing < 343.125)  return ">.....NW..|...N.....<"; // NWN
        if (bearing >= 343.125 && bearing < 354.375)  return ">...NW....|.N.......<";
        return "";
    }

}