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

#ifndef BOARD_PINOUT_H_
#define BOARD_PINOUT_H_

    //  Elecrow ThinkNode M5 v1.0 (GPS L76K) and v2.0 (GPS AG3352): revision detected at startup

    //  LoRa Radio
    #define HAS_SX1262
    #define HAS_TCXO
    #define RADIO_TCXO_VOLTAGE  3.3
    #define RADIO_SCLK_PIN      16
    #define RADIO_MISO_PIN      7
    #define RADIO_MOSI_PIN      15
    #define RADIO_CS_PIN        17
    #define RADIO_RST_PIN       6
    #define RADIO_DIO1_PIN      4
    #define RADIO_BUSY_PIN      5
    #define BOARD_LORA_EN       46

    //  Display
    #undef  OLED_SDA
    #undef  OLED_SCL
    #undef  OLED_RST

    #define HAS_SMALL_EPAPER                // 1.54" 200x200 with the common menu (HAS_EPAPER is for the boards with their own touch UI)
    #define EPD_CS              39
    #define EPD_DC              40
    #define EPD_RST             41
    #define EPD_BUSY            42
    #define EPD_SCLK            38
    #define EPD_MOSI            45

    //  GPS (as in the other boards: GPS_TX is the Tx of the GPS module)
    extern bool thinkNodeM5v2;              // the UART is crossed the other way between revisions
    #define GPS_TX              (thinkNodeM5v2 ? 20 : 19)
    #define GPS_RX              (thinkNodeM5v2 ? 19 : 20)
    #define GPS_RESET_PIN       13          // v1.0: LOW resets, v2.0: HIGH resets
    #define GPS_WAKEUP          11          // v1.0: LOW allows sleep, v2.0: RTC_INT, a rising edge wakes it up
    #define HAS_GPS_CTRL                    // GPS Eco Mode of each profile (v1.0: standby pin)
    #define HAS_GPS_SWITCH                  // slide switch on the side. On v1.0 it also cuts the power of the GPS
    #define GPS_SWITCH_PIN      (thinkNodeM5v2 ? 18 : 10)   // HIGH = on
    #define GPS_CORE_EN_PIN     10          // v2.0: 0.8V of the GPS core, v1.0: GPS switch (must stay as input)

    //  I/O expander PCA9557
    #define EXPANDER_ADDRESS    0x18
    #define EXPANDER_SDA        48
    #define EXPANDER_SCL        47
    #define EXPANDER_LED        1           // blue led
    #define EXPANDER_LED_EN     2
    #define EXPANDER_POWER_EN   4           // e-paper, GPS, LoRa and sensors
    #define EXPANDER_BACKLIGHT  5
    #define EXPANDER_VERSION    7           // HIGH: v2.0, LOW: v1.0

    //  OTHER
    #define BUTTON_PIN          21          // lower side button
    #define BUTTON2_PIN         14          // upper side button
    #define BUZZER_PIN          9
    #define BATTERY_PIN         8

    #define BOARD_I2C_SDA       2
    #define BOARD_I2C_SCL       1

    //  ecoMode 2: BLE off, GPS and board sleep, LoRa listens (SLEEP_Utils)
    #define HAS_BOARD_SLEEP
    #define BOARD_WAKE_BUTTONS  {BUTTON_PIN, BUTTON2_PIN}       // LOW = pressed
    #define BOARD_KEEP_PINS     {BOARD_LORA_EN, GPS_WAKEUP, GPS_RESET_PIN, GPS_CORE_EN_PIN, GPS_RX, GPS_TX, EPD_CS, EPD_RST, BUZZER_PIN, \
                                 EXPANDER_SDA, EXPANDER_SCL, BOARD_I2C_SDA, BOARD_I2C_SCL}     // same level while it sleeps. Radio and buttons are already included

#endif
