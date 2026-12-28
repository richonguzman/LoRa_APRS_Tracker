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

#ifndef TDECKPRO_BOARD_H_
#define TDECKPRO_BOARD_H_

#include <Arduino.h>


// All the I2C traffic of this board is done from the main loop task
namespace TDeckPro_Board {

    void    begin();                    // rails, SPI, I2C and charger. Call before display, LoRa and GPS
    bool    isV11();                    // V1.0 and V1.1 have different pins for the display and touch resets
    bool    deviceFound(uint8_t address);
    bool    bootButtonPressed();
    void    vibrate();
    void    gpsPower(bool on);          // u-blox M10: it sleeps with a command. Any other: power off, its memory keeps the backup supply
    void    gpsCheck();                 // every loop: the M10 has to obey, if not it is turned off
    bool    gpsIsChanging();            // it was told to sleep or to wake up and it is not confirmed yet
    bool    lightSleep(uint32_t milliseconds);      // LoRa keeps listening and GPS on. True if it was a key, a touch or BOOT
    void    prepareDeepSleep();         // everything off, BOOT button wakes the board

}

#endif
