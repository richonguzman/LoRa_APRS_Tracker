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

#ifndef T5S3_BOARD_H_
#define T5S3_BOARD_H_

#include <Arduino.h>


struct TouchState {
    bool    pressed;        // finger on the screen
    bool    home;           // capacitive "home" key below the screen
    int16_t x;
    int16_t y;
};

// All the I2C traffic of this board is done from the main loop task: Wire's Rx buffer is not safe between tasks.
namespace T5S3_Board {

    void    begin();                            // I2C, power rails and charger. Call before display, LoRa and GPS

    bool    epdPower(bool on);                  // TPS65185 rails, only needed while the panel is refreshing

    void    setBacklight(uint8_t duty);

    float   batteryVoltage();
    int     batteryCurrent();                   // mA, negative while discharging
    bool    usbConnected();

    bool    rtcRead(time_t &utc);               // false = never set or its battery ran out
    bool    rtcWrite(time_t utc);

    bool    touchBegin();
    bool    readTouch(TouchState &state);       // false = nothing new since last read
    bool    sideButtonPressed();
    bool    bootButtonPressed();

    void    lightSleep(uint32_t milliseconds);  // LoRa keeps listening and GPS stays powered
    void    prepareDeepSleep();                 // everything off, BOOT button wakes the board

}

#endif
