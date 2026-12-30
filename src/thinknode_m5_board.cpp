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

#ifdef THINKNODE_M5

#include <driver/rtc_io.h>
#include <soc/usb_serial_jtag_reg.h>
#include <logger.h>
#include <Wire.h>
#include "thinknode_m5_board.h"

#define PCA_INPUT       0x00
#define PCA_OUTPUT      0x01
#define PCA_POLARITY    0x02
#define PCA_CONFIG      0x03

extern logging::Logger logger;

bool    thinkNodeM5v2   = false;

uint8_t expanderOutput  = 0;
bool    backlightOn     = false;

const gpio_num_t gpsPins[] = {GPIO_NUM_10, GPIO_NUM_11, GPIO_NUM_13, GPIO_NUM_19, GPIO_NUM_20};


namespace ThinkNodeM5_Board {

    bool expanderWrite(uint8_t reg, uint8_t value) {
        Wire1.beginTransmission(EXPANDER_ADDRESS);
        Wire1.write(reg);
        Wire1.write(value);
        return Wire1.endTransmission() == 0;
    }

    bool expanderSet(uint8_t pin, bool level) {
        bitWrite(expanderOutput, pin, level);
        return expanderWrite(PCA_OUTPUT, expanderOutput);
    }

    bool readVersionPin() {
        Wire1.beginTransmission(EXPANDER_ADDRESS);
        Wire1.write(PCA_INPUT);
        if (Wire1.endTransmission(false) != 0) return false;
        if (Wire1.requestFrom((uint8_t)EXPANDER_ADDRESS, (uint8_t)1) != 1) return false;
        return bitRead(Wire1.read(), EXPANDER_VERSION);
    }

    void gpsBegin() {
        // GPIO19 and 20 start as the native USB: give them to the GPS
        CLEAR_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_USB_PAD_ENABLE);

        pinMode(GPS_SWITCH_PIN, INPUT);
        if (thinkNodeM5v2) {
            pinMode(GPS_RESET_PIN, OUTPUT);
            digitalWrite(GPS_RESET_PIN, LOW);
            pinMode(GPS_WAKEUP, OUTPUT);
            digitalWrite(GPS_WAKEUP, LOW);
            pinMode(GPS_CORE_EN_PIN, OUTPUT);
            digitalWrite(GPS_CORE_EN_PIN, LOW);
            delay(10);
            digitalWrite(GPS_CORE_EN_PIN, HIGH);
            delay(100);
            digitalWrite(GPS_WAKEUP, HIGH);    // the wake up edge only counts with the core already powered
            delay(10);
            digitalWrite(GPS_WAKEUP, LOW);
        } else {
            pinMode(GPS_CORE_EN_PIN, INPUT);
            pinMode(GPS_WAKEUP, OUTPUT);
            digitalWrite(GPS_WAKEUP, HIGH);
            pinMode(GPS_RESET_PIN, OUTPUT);
            digitalWrite(GPS_RESET_PIN, LOW);   // after a power off it can start stuck, without sending anything
            delay(150);
            digitalWrite(GPS_RESET_PIN, HIGH);
        }
    }

    void begin() {
        for (gpio_num_t pin : gpsPins) {            // held or isolated by prepareDeepSleep()
            rtc_gpio_hold_dis(pin);
            rtc_gpio_deinit(pin);
        }
        rtc_gpio_deinit((gpio_num_t)BUTTON_PIN);

        Wire.begin(BOARD_I2C_SDA, BOARD_I2C_SCL);
        Wire1.begin(EXPANDER_SDA, EXPANDER_SCL);

        expanderOutput = 0;
        bitSet(expanderOutput, EXPANDER_POWER_EN);
        const uint8_t outputs = bit(EXPANDER_LED) | bit(EXPANDER_LED_EN) | bit(EXPANDER_POWER_EN) | bit(EXPANDER_BACKLIGHT);
        bool expanderFound = expanderWrite(PCA_OUTPUT, expanderOutput);
        expanderFound &= expanderWrite(PCA_POLARITY, 0x00);         // it starts with half of the inputs inverted
        expanderFound &= expanderWrite(PCA_CONFIG, (uint8_t)~outputs);
        if (!expanderFound) logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "M5", "PCA9557 not found: no LoRa, GPS or display power");
        delay(5);

        uint8_t highReadings = 0;
        for (int i = 0; i < 10; i++) highReadings += readVersionPin();
        thinkNodeM5v2 = highReadings >= 3;
        logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "M5", "ThinkNode M5 %s", thinkNodeM5v2 ? "v2.0 (GPS AG3352)" : "v1.0 (GPS L76K)");

        pinMode(BOARD_LORA_EN, OUTPUT);
        digitalWrite(BOARD_LORA_EN, HIGH);

        gpsBegin();
    }

    void setBacklight(bool on) {
        backlightOn = on;
        expanderSet(EXPANDER_BACKLIGHT, on);
    }

    void toggleBacklight() {
        setBacklight(!backlightOn);
    }

    void setLed(bool on) {
        static bool ledOn = false;
        if (on == ledOn) return;                    // it is asked in every loop
        ledOn = on;
        bitWrite(expanderOutput, EXPANDER_LED_EN, on);
        expanderSet(EXPANDER_LED, on);
    }

    void gpsPower(bool on) {
        // v1.0: standby of the L76K, it keeps its memory for a hot start.
        // v2.0: the AG3352 needs other steps (not tested yet), so it stays on and it is only not used
        if (!thinkNodeM5v2) digitalWrite(GPS_WAKEUP, on ? HIGH : LOW);
    }

    void prepareDeepSleep() {
        if (thinkNodeM5v2) {
            digitalWrite(GPS_WAKEUP, LOW);
            digitalWrite(GPS_CORE_EN_PIN, LOW);
            rtc_gpio_hold_en((gpio_num_t)GPS_CORE_EN_PIN);
        }
        for (gpio_num_t pin : gpsPins) {            // a driven pin would power the GPS from its inputs and leave it stuck
            if (!thinkNodeM5v2 || pin != (gpio_num_t)GPS_CORE_EN_PIN) rtc_gpio_isolate(pin);
        }
        digitalWrite(BOARD_LORA_EN, LOW);
        expanderOutput = 0;
        expanderWrite(PCA_OUTPUT, expanderOutput);

        const uint32_t releaseTime = millis();      // still pressed: it would wake up right away
        pinMode(BUTTON_PIN, INPUT_PULLUP);
        while (digitalRead(BUTTON_PIN) == LOW && millis() - releaseTime < 10 * 1000) delay(10);
        rtc_gpio_pullup_en((gpio_num_t)BUTTON_PIN);
        rtc_gpio_pulldown_dis((gpio_num_t)BUTTON_PIN);
        esp_sleep_enable_ext0_wakeup((gpio_num_t)BUTTON_PIN, 0);
    }

}

#endif
