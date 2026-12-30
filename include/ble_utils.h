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

#ifndef BLE_UTILS_H_
#define BLE_UTILS_H_

#include <Arduino.h>
#include "board_pinout.h"


namespace BLE_Utils {

    void stop();
    void setup();
    #ifdef HAS_BOARD_SLEEP
        void checkEcoMode();        // turns BLE on or off as the beacon in use needs, without a restart
    #endif
    void sendToLoRa();
    void sendToPhone(const String& packet);
    void sendNMEAToPhone(const String& sentence);

}

#endif