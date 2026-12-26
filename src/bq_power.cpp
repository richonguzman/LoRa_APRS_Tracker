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

#ifdef HAS_BQ27220

#include <logger.h>
#include <Wire.h>
#include "bq_power.h"

#define BQ27220_ADDR        0x55
#define BQ25896_ADDR        0x6B

extern logging::Logger  logger;


namespace BQ_Power {

    bool writeReg(uint8_t address, uint8_t reg, const uint8_t* data, size_t length) {
        Wire.beginTransmission(address);
        Wire.write(reg);
        Wire.write(data, length);
        return Wire.endTransmission() == 0;
    }

    bool writeReg8(uint8_t address, uint8_t reg, uint8_t value) {
        return writeReg(address, reg, &value, 1);
    }

    bool readReg(uint8_t address, uint8_t reg, uint8_t* data, size_t length) {
        Wire.beginTransmission(address);
        Wire.write(reg);
        if (Wire.endTransmission(false) != 0) return false;
        if (Wire.requestFrom(address, static_cast<uint8_t>(length)) != length) return false;
        for (size_t i = 0; i < length; i++) data[i] = Wire.read();
        return true;
    }

    bool updateReg8(uint8_t address, uint8_t reg, uint8_t mask, uint8_t value) {
        uint8_t current;
        if (!readReg(address, reg, &current, 1)) return false;
        return writeReg8(address, reg, (current & ~mask) | (value & mask));
    }

    void setupCharger() {
        // BQ25896: its default charge current (2A) is too high for the 1400-1500mAh batteries of these boards
        bool charger = updateReg8(BQ25896_ADDR, 0x07, 0x30, 0x00);          // watchdog off, if not it goes back to defaults
        charger = updateReg8(BQ25896_ADDR, 0x03, 0x20, 0x00) && charger;    // OTG off
        charger = updateReg8(BQ25896_ADDR, 0x04, 0x7F, 512 / 64) && charger;
        if (!charger) logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "BQ25896", "Charger setup failed");
    }

    float batteryVoltage() {
        uint8_t data[2];
        if (!readReg(BQ27220_ADDR, 0x08, data, 2)) return 0.0;
        return (data[0] | (data[1] << 8)) / 1000.0;
    }

    int batteryCurrent() {
        uint8_t data[2];
        if (!readReg(BQ27220_ADDR, 0x0C, data, 2)) return 0;
        return static_cast<int16_t>(data[0] | (data[1] << 8));
    }

    bool usbConnected() {
        uint8_t status = 0;
        if (!readReg(BQ25896_ADDR, 0x0B, &status, 1)) return false;
        return (status & 0xE4) != 0;                // VBUS_STAT | PG_STAT
    }

    void batteryOff() {
        // REG09: BATFET_DIS (bit 5) without delay (bit 3). Only the PWR button (QON pin) or USB connect it again
        updateReg8(BQ25896_ADDR, 0x09, 0x28, 0x20);
        delay(1000);
        updateReg8(BQ25896_ADDR, 0x09, 0x20, 0x00);     // still on, there is USB: if not undone the board would turn off without it
    }

}

#endif
