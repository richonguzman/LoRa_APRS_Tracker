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

#ifdef TTGO_T_DECK_PRO

#include <driver/gpio.h>
#include <esp_sleep.h>
#include <logger.h>
#include <Wire.h>
#include <SPI.h>
#include "tdeckpro_board.h"
#include "tdeckpro_input.h"
#include "bq_power.h"

#define DRV2605_ADDR        0x5A        // vibration driver, only in V1.1

extern logging::Logger  logger;
extern bool             disableGPS;
extern bool             operationDone;
extern HardwareSerial   gpsSerial;

bool    boardIsV11      = false;


namespace TDeckPro_Board {

    const uint8_t railPins[] = {BOARD_LORA_EN, BOARD_GPS_EN, BOARD_MODEM_EN};

    void setOutput(uint8_t pin, bool level) {
        digitalWrite(pin, level);       // level first, so the pin doesn't glitch
        pinMode(pin, OUTPUT);
        digitalWrite(pin, level);
    }

    bool deviceFound(uint8_t address) {
        Wire.beginTransmission(address);
        return Wire.endTransmission() == 0;
    }

    void detectRevision() {
        setOutput(BOARD_MOTOR_PIN, HIGH);       // V1.1: enables the vibration driver. V1.0: moves the motor for a moment
        delay(10);
        for (int i = 0; i < 3 && !boardIsV11; i++) {
            uint8_t status = 0;
            if (deviceFound(DRV2605_ADDR) && BQ_Power::readReg(DRV2605_ADDR, 0x00, &status, 1)) boardIsV11 = (status >> 5) == 3 || (status >> 5) == 7;   // DRV2605 / DRV2605L
            if (!boardIsV11) delay(5);
        }
        setOutput(BOARD_MOTOR_PIN, LOW);
        logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "TDeckPro", "Board revision: %s", boardIsV11 ? "V1.1" : "V1.0");
    }

    bool isV11() {
        return boardIsV11;
    }

    void begin() {
        gpio_deep_sleep_hold_dis();             // released here in case we come from "power off"
        for (uint8_t pin : railPins) gpio_hold_dis((gpio_num_t)pin);

        pinMode(BOARD_BOOT_PIN, INPUT_PULLUP);
        setOutput(KEYBOARD_LED, LOW);

        // SPI bus shared by LoRa, e-paper and SD: nobody selected
        setOutput(RADIO_CS_PIN, HIGH);
        setOutput(EPD_CS, HIGH);
        setOutput(BOARD_SDCARD_CS, HIGH);
        SPI.begin(RADIO_SCLK_PIN, RADIO_MISO_PIN, RADIO_MOSI_PIN);

        setOutput(BOARD_MODEM_EN, LOW);
        setOutput(BOARD_LORA_EN, HIGH);
        setOutput(BOARD_GPS_EN, disableGPS ? LOW : HIGH);       // here the GPS has its own rail
        setOutput(TOUCH_RST_V11, HIGH);         // V1.0: rail of the gyroscope, on because it shares the I2C bus

        Wire.begin(BOARD_I2C_SDA, BOARD_I2C_SCL);
        Wire.setClock(400000);
        Wire.setTimeOut(50);
        delay(100);

        detectRevision();
        setOutput(TOUCH_RST_V10, boardIsV11 ? LOW : HIGH);      // V1.1: backlight off. V1.0: touch out of reset

        BQ_Power::setupCharger();
    }

    bool bootButtonPressed() {
        return digitalRead(BOARD_BOOT_PIN) == LOW;
    }

    void vibrate() {
        digitalWrite(BOARD_MOTOR_PIN, HIGH);            // V1.0: motor. V1.1: driver enabled
        if (boardIsV11) {
            delay(2);
            BQ_Power::writeReg8(DRV2605_ADDR, 0x01, 0x00);      // out of standby, started from I2C
            BQ_Power::writeReg8(DRV2605_ADDR, 0x03, 0x01);      // library 1
            BQ_Power::writeReg8(DRV2605_ADDR, 0x04, 0x01);      // effect 1: strong click
            BQ_Power::writeReg8(DRV2605_ADDR, 0x05, 0x00);
            BQ_Power::writeReg8(DRV2605_ADDR, 0x0C, 0x01);      // go
        }
        delay(200);
        digitalWrite(BOARD_MOTOR_PIN, LOW);
    }

    bool lightSleep(uint32_t milliseconds) {
        const gpio_num_t dio1       = (gpio_num_t)RADIO_DIO1_PIN;
        const gpio_num_t inputs[]   = {(gpio_num_t)BOARD_BOOT_PIN, (gpio_num_t)KEYBOARD_INT, (gpio_num_t)TOUCH_INT_PIN};

        // pins that must keep their level while sleeping (LoRa and its power above all, or the radio stops listening)
        const uint8_t keepPins[] = {BOARD_LORA_EN, BOARD_GPS_EN, BOARD_MODEM_EN, RADIO_RST_PIN, RADIO_CS_PIN, RADIO_DIO1_PIN, RADIO_BUSY_PIN,
                                    EPD_CS, BOARD_SDCARD_CS, TOUCH_RST_V10, TOUCH_RST_V11, TOUCH_INT_PIN, KEYBOARD_INT, KEYBOARD_LED,
                                    BOARD_MOTOR_PIN, BOARD_BOOT_PIN, BOARD_I2C_SDA, BOARD_I2C_SCL, GPS_RX, GPS_TX};
        for (uint8_t pin : keepPins) gpio_sleep_sel_dis((gpio_num_t)pin);
        if (boardIsV11) gpio_sleep_sel_dis((gpio_num_t)EPD_RST_V11);

        bool userWake = false;
        gpio_intr_disable(dio1);                    // level wake up would fire the RadioLib interrupt nonstop
        gpio_intr_disable((gpio_num_t)TOUCH_INT_PIN);
        if (!operationDone && digitalRead(RADIO_DIO1_PIN) == LOW) {
            gpio_wakeup_enable(dio1, GPIO_INTR_HIGH_LEVEL);
            for (gpio_num_t pin : inputs) {
                if (digitalRead(pin) == HIGH) gpio_wakeup_enable(pin, GPIO_INTR_LOW_LEVEL);     // already low would never sleep
            }
            esp_sleep_enable_gpio_wakeup();
            esp_sleep_enable_timer_wakeup(milliseconds * 1000ULL);

            esp_light_sleep_start();

            userWake = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO && digitalRead(RADIO_DIO1_PIN) == LOW;
            esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
            gpio_wakeup_disable(dio1);
            for (gpio_num_t pin : inputs) gpio_wakeup_disable(pin);
        }
        gpio_set_intr_type(dio1, GPIO_INTR_POSEDGE);
        gpio_set_intr_type((gpio_num_t)TOUCH_INT_PIN, GPIO_INTR_NEGEDGE);
        if (digitalRead(RADIO_DIO1_PIN) == HIGH) operationDone = true;     // the rising edge happened while sleeping
        gpio_intr_enable(dio1);
        gpio_intr_enable((gpio_num_t)TOUCH_INT_PIN);

        // neither a key nor BOOT: it must be a finger, not only a pulse of the touch chip
        if (userWake && digitalRead(BOARD_BOOT_PIN) == HIGH && digitalRead(KEYBOARD_INT) == HIGH) return TDeckPro_Input::fingerOnDisplay();
        return userWake;
    }

    void gpsPower(bool on) {
        static uint32_t baud = GPS_BAUDRATE;
        if (on) {
            digitalWrite(BOARD_GPS_EN, HIGH);
            gpsSerial.setRxBufferSize(2048);        // the e-paper refresh stops the main loop for 0.7 s
            gpsSerial.begin(baud, SERIAL_8N1, GPS_TX, GPS_RX);
        } else {
            if (gpsSerial.baudRate() > 0) baud = gpsSerial.baudRate();
            gpsSerial.end();
            pinMode(GPS_RX, INPUT);                 // without power its pins must not be driven
            pinMode(GPS_TX, INPUT);
            digitalWrite(BOARD_GPS_EN, LOW);
        }
    }

    void prepareDeepSleep() {
        TDeckPro_Input::touchOff();
        digitalWrite(KEYBOARD_LED, LOW);
        if (boardIsV11) digitalWrite(TOUCH_RST_V10, LOW);       // backlight
        for (uint8_t pin : railPins) {
            digitalWrite(pin, LOW);
            gpio_hold_en((gpio_num_t)pin);
        }
        gpio_deep_sleep_hold_en();
        esp_sleep_enable_ext0_wakeup((gpio_num_t)BOARD_BOOT_PIN, 0);
    }

}

#endif
