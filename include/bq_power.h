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

#ifndef BQ_POWER_H_
#define BQ_POWER_H_

#include <Arduino.h>


// BQ27220 (fuel gauge) + BQ25896 (charger): T5S3 E-Paper and T-Deck Pro
namespace BQ_Power {

    bool    writeReg(uint8_t address, uint8_t reg, const uint8_t* data, size_t length);
    bool    writeReg8(uint8_t address, uint8_t reg, uint8_t value);
    bool    readReg(uint8_t address, uint8_t reg, uint8_t* data, size_t length);
    bool    updateReg8(uint8_t address, uint8_t reg, uint8_t mask, uint8_t value);

    void    setupCharger();
    float   batteryVoltage();
    int     batteryCurrent();       // mA, negative while discharging
    bool    usbConnected();
    void    batteryOff();           // the charger disconnects the battery: nothing has power. It only returns if it failed

}

#endif
