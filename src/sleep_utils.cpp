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
#include <TinyGPS++.h>


extern Configuration    Config;
extern uint32_t         lastGPSTime;
extern uint32_t         lastTxTime;
extern uint32_t         txInterval;
extern bool             smartBeaconActive;
extern bool             gpsIsActive;
extern TinyGPSPlus      gps;

bool gpsShouldSleep     = false;
uint32_t gpsWakeUpTime  = 0;        // 0 = not waiting for the first position


namespace SLEEP_Utils {

    void gpsSleep() {
        #ifdef HAS_GPS_CTRL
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
        #ifdef HAS_GPS_CTRL
            if (!gpsIsActive) {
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
        if (gpsShouldSleep) {
            gpsSleep();
        }
    }

}