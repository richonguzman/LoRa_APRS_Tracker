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

#ifndef SLEEP_UTILS_H_
#define SLEEP_UTILS_H_

#include <Arduino.h>


namespace SLEEP_Utils {

    bool gpsEcoModeActive();    // the ecoMode of the beacon in use lets the GPS sleep
    void gpsSleep();
    void gpsWakeUp();
    int32_t gpsWakeUpIn();      // GPS Eco Mode: ms until the GPS is needed again, negative = now
    void checkIfGPSShouldSleep();
    void checkGPSSwitch();
    bool gpsPositionIsOld();    // GPS is off, or on again but still without a new position
    bool gpsSwitchedOff();      // only boards with a GPS switch: nothing wakes up the GPS until it is on again

}

#endif