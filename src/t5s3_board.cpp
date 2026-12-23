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

#ifdef HAS_EPAPER

#include <driver/gpio.h>
#include <esp_sleep.h>
#include <logger.h>
#include <Wire.h>
#include "t5s3_board.h"
#include "TimeLib.h"

#define PCA9535_ADDR        0x20
#define PCF8563_ADDR        0x51
#define BQ27220_ADDR        0x55
#define TPS65185_ADDR       0x68
#define BQ25896_ADDR        0x6B

// PCA9535 pins (0-7 = port 0, 8-15 = port 1)
#define PCA_LORA_GPS_EN     0
#define PCA_EPD_OE          8
#define PCA_EPD_MODE        9
#define PCA_BUTTON          10
#define PCA_TPS_PWRUP       11
#define PCA_TPS_VCOM        12
#define PCA_TPS_WAKEUP      13
#define PCA_TPS_PWR_GOOD    14
#define PCA_TPS_INT         15

#define EPD_VCOM_MV         1600    // absolute value, VCOM is negative
#define BACKLIGHT_CHANNEL   7
#define BACKLIGHT_FREQ      1000    // the LED driver accepts PWM on its enable pin only up to ~1kHz

extern logging::Logger  logger;
extern bool             operationDone;

uint16_t    pcaOutput       = 0;
uint8_t     touchAddress    = 0;


namespace T5S3_Board {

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

    bool pcaWrite(uint8_t pin, bool level) {
        if (level) {
            pcaOutput |= (1U << pin);
        } else {
            pcaOutput &= ~(1U << pin);
        }
        uint8_t port = pin / 8;
        return writeReg8(PCA9535_ADDR, 0x02 + port, (pcaOutput >> (8 * port)) & 0xFF);
    }

    bool pcaRead(uint8_t pin) {
        uint8_t value = 0xFF;
        readReg(PCA9535_ADDR, pin / 8, &value, 1);
        return value & (1U << (pin % 8));
    }

    void setBacklight(uint8_t duty) {
        ledcWrite(BACKLIGHT_CHANNEL, duty);
    }

    void begin() {
        gpio_deep_sleep_hold_dis();                         // released here in case we come from "power off"
        gpio_hold_dis((gpio_num_t)TOUCH_RST_PIN);
        gpio_hold_dis((gpio_num_t)RADIO_RST_PIN);

        pinMode(BOARD_BOOT_PIN, INPUT_PULLUP);
        pinMode(BOARD_EXPANDER_INT, INPUT_PULLUP);
        pinMode(RADIO_CS_PIN, OUTPUT);
        digitalWrite(RADIO_CS_PIN, HIGH);
        pinMode(BOARD_SDCARD_CS, OUTPUT);
        digitalWrite(BOARD_SDCARD_CS, HIGH);

        ledcSetup(BACKLIGHT_CHANNEL, BACKLIGHT_FREQ, 8);
        ledcAttachPin(BOARD_BL_PIN, BACKLIGHT_CHANNEL);
        setBacklight(0);

        Wire.begin(BOARD_I2C_SDA, BOARD_I2C_SCL);
        Wire.setClock(400000);
        Wire.setTimeOut(50);

        // outputs first, then direction, so no pin glitches. LoRa + GPS rail ON, EPD rails OFF
        pcaOutput = (1U << PCA_LORA_GPS_EN);
        uint8_t outputs[2]      = {static_cast<uint8_t>(pcaOutput & 0xFF), static_cast<uint8_t>(pcaOutput >> 8)};
        const uint8_t inputs    = (1U << (PCA_BUTTON - 8)) | (1U << (PCA_TPS_PWR_GOOD - 8)) | (1U << (PCA_TPS_INT - 8));
        const uint8_t config[2] = {0x00, inputs};           // port 0: IO1-IO7 are not connected, as inputs they would float and fire the wake up interrupt
        if (!writeReg(PCA9535_ADDR, 0x02, outputs, 2) || !writeReg(PCA9535_ADDR, 0x06, config, 2)) {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "T5S3", "PCA9535 not found: no LoRa, GPS or display power");
        }

        // BQ25896: its default charge current (2A) is too high for the 1500mAh battery
        bool charger = updateReg8(BQ25896_ADDR, 0x07, 0x30, 0x00);          // watchdog off, if not it goes back to defaults
        charger = updateReg8(BQ25896_ADDR, 0x03, 0x20, 0x00) && charger;    // OTG off
        charger = updateReg8(BQ25896_ADDR, 0x04, 0x7F, 512 / 64) && charger;
        if (!charger) logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "T5S3", "BQ25896 charger setup failed");
        delay(100);     // LoRa + GPS rail

        time_t utc;
        if (rtcRead(utc)) {
            setTime(utc);
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "T5S3", "Time from RTC: %04d-%02d-%02d %02d:%02d:%02d UTC", year(utc), month(utc), day(utc), hour(utc), minute(utc), second(utc));
        } else {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "T5S3", "RTC without time: waiting for GPS");
        }
    }

    bool epdPower(bool on) {
        if (!on) {
            pcaWrite(PCA_EPD_OE, false);
            pcaWrite(PCA_EPD_MODE, false);
            pcaWrite(PCA_TPS_PWRUP, false);
            pcaWrite(PCA_TPS_VCOM, false);
            delay(1);
            pcaWrite(PCA_TPS_WAKEUP, false);
            return true;
        }
        pcaWrite(PCA_EPD_OE, true);
        pcaWrite(PCA_EPD_MODE, true);
        pcaWrite(PCA_TPS_WAKEUP, true);
        pcaWrite(PCA_TPS_PWRUP, true);
        pcaWrite(PCA_TPS_VCOM, true);
        delay(1);
        uint32_t start = millis();
        while (!pcaRead(PCA_TPS_PWR_GOOD)) {
            if (millis() - start > 400) {
                logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "T5S3", "EPD power rails failed");
                epdPower(false);
                return false;
            }
            delay(1);
        }
        writeReg8(TPS65185_ADDR, 0x01, 0x3F);       // enable all the rails
        const uint16_t vcom         = EPD_VCOM_MV / 10;
        const uint8_t vcomData[2]   = {static_cast<uint8_t>(vcom & 0xFF), static_cast<uint8_t>(vcom >> 8)};
        writeReg(TPS65185_ADDR, 0x03, vcomData, 2);
        start = millis();
        uint8_t powerGood = 0;
        while (!readReg(TPS65185_ADDR, 0x0F, &powerGood, 1) || (powerGood & 0xFA) != 0xFA) {
            if (millis() - start > 400) {
                logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "T5S3", "TPS65185 not ready (0x%02X)", powerGood);
                epdPower(false);
                return false;
            }
            delay(1);
        }
        return true;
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

    uint8_t toBcd(uint8_t value)    { return ((value / 10) << 4) | (value % 10); }
    uint8_t fromBcd(uint8_t value)  { return (value >> 4) * 10 + (value & 0x0F); }

    // PCF8563 (UTC, own battery): seconds, minutes, hours, day, weekday, month, year from register 0x02
    bool rtcRead(time_t &utc) {
        uint8_t data[7];
        if (!readReg(PCF8563_ADDR, 0x02, data, 7)) return false;
        if (data[0] & 0x80) return false;           // VL: it lost its power, the time is not reliable
        tmElements_t element;
        element.Second  = fromBcd(data[0] & 0x7F);
        element.Minute  = fromBcd(data[1] & 0x7F);
        element.Hour    = fromBcd(data[2] & 0x3F);
        element.Day     = fromBcd(data[3] & 0x3F);
        element.Month   = fromBcd(data[5] & 0x1F);
        const int year  = 2000 + fromBcd(data[6]);
        if (element.Second > 59 || element.Minute > 59 || element.Hour > 23 || element.Day < 1 || element.Day > 31) return false;
        if (element.Month < 1 || element.Month > 12 || year < 2026 || year >= 2080) return false;
        element.Year    = CalendarYrToTm(year);
        utc = makeTime(element);
        return true;
    }

    bool rtcWrite(time_t utc) {
        tmElements_t element;
        breakTime(utc, element);
        const uint8_t data[7] = {toBcd(element.Second), toBcd(element.Minute), toBcd(element.Hour), toBcd(element.Day),
                                static_cast<uint8_t>(element.Wday - 1), toBcd(element.Month), toBcd(tmYearToCalendar(element.Year) - 2000)};
        const uint8_t control[2] = {0x00, 0x00};    // running, no alarm, no timer
        return writeReg(PCF8563_ADDR, 0x00, control, 2) && writeReg(PCF8563_ADDR, 0x02, data, 7);
    }

    bool touchReadReg(uint16_t reg, uint8_t* data, size_t length) {
        Wire.beginTransmission(touchAddress);
        Wire.write(reg >> 8);
        Wire.write(reg & 0xFF);
        if (Wire.endTransmission(false) != 0) return false;
        if (Wire.requestFrom(touchAddress, static_cast<uint8_t>(length)) != length) return false;
        for (size_t i = 0; i < length; i++) data[i] = Wire.read();
        return true;
    }

    void touchClearStatus() {
        Wire.beginTransmission(touchAddress);
        Wire.write(0x81);
        Wire.write(0x4E);
        Wire.write(0x00);
        Wire.endTransmission();
    }

    bool touchBegin() {
        for (uint8_t address : {0x5D, 0x14}) {      // INT level while RST is released selects the I2C address
            pinMode(TOUCH_INT_PIN, OUTPUT);
            digitalWrite(TOUCH_INT_PIN, address == 0x5D ? LOW : HIGH);
            pinMode(TOUCH_RST_PIN, OUTPUT);
            digitalWrite(TOUCH_RST_PIN, LOW);
            delay(20);
            digitalWrite(TOUCH_RST_PIN, HIGH);
            delay(60);
            pinMode(TOUCH_INT_PIN, INPUT_PULLUP);
            delay(50);
            touchAddress = address;
            uint8_t productId[4];
            if (touchReadReg(0x8140, productId, 4)) {
                touchClearStatus();
                logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "T5S3", "Touch GT911 found at 0x%02X", address);
                return true;
            }
        }
        touchAddress = 0;
        logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "T5S3", "Touch GT911 not found");
        return false;
    }

    bool readTouch(TouchState &state) {
        if (touchAddress == 0) return false;
        uint8_t status;
        if (!touchReadReg(0x814E, &status, 1) || !(status & 0x80)) return false;
        state.home      = status & 0x10;
        state.pressed   = (status & 0x0F) > 0;
        uint8_t data[5];                            // track id, x (2), y (2)
        bool valid = !state.pressed || touchReadReg(0x814F, data, 5);
        touchClearStatus();
        if (!valid) return false;
        if (state.pressed) {
            state.x = data[1] | (data[2] << 8);
            state.y = data[3] | (data[4] << 8);
        }
        return true;
    }

    bool sideButtonPressed() {
        return !pcaRead(PCA_BUTTON);
    }

    bool bootButtonPressed() {
        return digitalRead(BOARD_BOOT_PIN) == LOW;
    }

    void lightSleep(uint32_t milliseconds) {
        const gpio_num_t dio1       = (gpio_num_t)RADIO_DIO1_PIN;
        const gpio_num_t touchInt   = (gpio_num_t)TOUCH_INT_PIN;
        const gpio_num_t bootPin    = (gpio_num_t)BOARD_BOOT_PIN;
        const gpio_num_t pcaInt     = (gpio_num_t)BOARD_EXPANDER_INT;

        if (touchAddress != 0) touchClearStatus();
        pcaRead(PCA_BUTTON);                        // reading the port releases the expander interrupt
        delay(2);

        // pins that must keep their level while sleeping (LoRa RST/CS above all, or the radio stops listening)
        const uint8_t keepPins[] = {RADIO_RST_PIN, RADIO_CS_PIN, RADIO_DIO1_PIN, RADIO_BUSY_PIN, TOUCH_RST_PIN, TOUCH_INT_PIN, BOARD_BOOT_PIN,
                                    BOARD_EXPANDER_INT, BOARD_SDCARD_CS, BOARD_BL_PIN, BOARD_I2C_SDA, BOARD_I2C_SCL, GPS_RX, GPS_TX};
        for (uint8_t pin : keepPins) gpio_sleep_sel_dis((gpio_num_t)pin);

        gpio_intr_disable(dio1);                    // level wake up would fire the RadioLib interrupt nonstop
        if (!operationDone && digitalRead(RADIO_DIO1_PIN) == LOW) {
            gpio_wakeup_enable(dio1, GPIO_INTR_HIGH_LEVEL);
            gpio_wakeup_enable(bootPin, GPIO_INTR_LOW_LEVEL);
            if (digitalRead(TOUCH_INT_PIN) == HIGH) gpio_wakeup_enable(touchInt, GPIO_INTR_LOW_LEVEL);      // already low would never sleep
            if (digitalRead(BOARD_EXPANDER_INT) == HIGH) gpio_wakeup_enable(pcaInt, GPIO_INTR_LOW_LEVEL);
            esp_sleep_enable_gpio_wakeup();
            esp_sleep_enable_timer_wakeup(milliseconds * 1000ULL);

            esp_light_sleep_start();

            esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
            gpio_wakeup_disable(dio1);
            gpio_wakeup_disable(bootPin);
            gpio_wakeup_disable(touchInt);
            gpio_wakeup_disable(pcaInt);
        }
        gpio_set_intr_type(dio1, GPIO_INTR_POSEDGE);
        if (digitalRead(RADIO_DIO1_PIN) == HIGH) operationDone = true;     // the rising edge happened while sleeping
        gpio_intr_enable(dio1);
    }

    void prepareDeepSleep() {
        setBacklight(0);
        digitalWrite(TOUCH_RST_PIN, LOW);
        digitalWrite(RADIO_RST_PIN, LOW);
        gpio_hold_en((gpio_num_t)TOUCH_RST_PIN);
        gpio_hold_en((gpio_num_t)RADIO_RST_PIN);
        gpio_deep_sleep_hold_en();
        pcaWrite(PCA_LORA_GPS_EN, false);
        esp_sleep_enable_ext0_wakeup((gpio_num_t)BOARD_BOOT_PIN, 0);
    }

}

#endif
