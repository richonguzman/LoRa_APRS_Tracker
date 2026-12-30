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

    //  LilyGo T5 E-Paper S3 Pro (H752-01) with 433MHz SX1262 and GPS

    //  LoRa Radio
    #define HAS_SX1262
    #define HAS_TCXO
    #define RADIO_TCXO_VOLTAGE  2.4
    #define RADIO_SCLK_PIN      14
    #define RADIO_MISO_PIN      21
    #define RADIO_MOSI_PIN      13
    #define RADIO_CS_PIN        46
    #define RADIO_RST_PIN       1
    #define RADIO_DIO1_PIN      10
    #define RADIO_BUSY_PIN      47
    #define RADIO_MIN_FREQ      420000000   // 433MHz module: Tx is blocked outside the 70cm band
    #define RADIO_MAX_FREQ      450000000

    //  Display
    #undef  OLED_SDA
    #undef  OLED_SCL
    #undef  OLED_RST

    #define NO_WEB_CONFIG                   // everything is configured on its own screen
    #define HAS_EPAPER                      // ED047TC1 960x540 (used as 540x960) + GT911 touch

    #define EPD_D0              5
    #define EPD_D1              6
    #define EPD_D2              7
    #define EPD_D3              15
    #define EPD_D4              16
    #define EPD_D5              17
    #define EPD_D6              18
    #define EPD_D7              8
    #define EPD_CKH             4
    #define EPD_CKV             48
    #define EPD_STH             41
    #define EPD_STV             45
    #define EPD_LE              42

    #define TOUCH_INT_PIN       3
    #define TOUCH_RST_PIN       9

    //  GPS (power shared with LoRa: PCA9535 IO0_0)
    #define GPS_RX              43
    #define GPS_TX              44

    //  OTHER
    #define HAS_BOARD_SLEEP                 // ecoMode 2 of each beacon: board sleeps and BLE is off. The GPS stays on
    #define HAS_BQ27220                     // I2C fuel gauge, there is no battery ADC pin
    #define BOARD_I2C_SDA       39
    #define BOARD_I2C_SCL       40
    #define BOARD_SDCARD_CS     12
    #define BOARD_BL_PIN        11
    #define BOARD_BOOT_PIN      0
    #define BOARD_EXPANDER_INT  38

#endif
