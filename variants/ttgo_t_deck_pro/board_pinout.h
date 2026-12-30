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

    //  LilyGo T-Deck Pro V1.0 and V1.1 (revision detected at startup) with 433MHz SX1262 and GPS

    //  LoRa Radio (SPI shared with e-paper and SD)
    #define HAS_SX1262
    #define HAS_TCXO
    #define RADIO_TCXO_VOLTAGE  2.4
    #define RADIO_SCLK_PIN      36
    #define RADIO_MISO_PIN      47
    #define RADIO_MOSI_PIN      33
    #define RADIO_CS_PIN        3
    #define RADIO_RST_PIN       4
    #define RADIO_DIO1_PIN      5
    #define RADIO_BUSY_PIN      6
    #define RADIO_MIN_FREQ      420000000   // 433MHz module: Tx is blocked outside the 70cm band
    #define RADIO_MAX_FREQ      450000000

    //  Display
    #undef  OLED_SDA
    #undef  OLED_SCL
    #undef  OLED_RST

    #define HAS_EPAPER                      // GDEQ031T10 240x320 (UC8253)
    #define EPD_CS              34
    #define EPD_DC              35
    #define EPD_BUSY            37
    #define EPD_RST_V11         16          // V1.0: not connected

    //  GPS
    #define GPS_RX              43
    #define GPS_TX              44
    #define GPS_BAUDRATE        38400
    #define HAS_GPS_CTRL                    // GPS Eco Mode: it has its own power rail (BOARD_GPS_EN)

    //  Power rails
    #define BOARD_LORA_EN       46
    #define BOARD_GPS_EN        39
    #define BOARD_MODEM_EN      41          // 4G modem or audio amplifier: not used

    //  Touch
    #define TOUCH_INT_PIN       12
    #define TOUCH_RST_V10       45          // V1.1: backlight of the display
    #define TOUCH_RST_V11       38          // V1.0: 1.8V rail of the gyroscope

    //  WiFi
    #define WIFI_AP_TX_POWER    WIFI_POWER_8_5dBm   // only used next to the board: full power is not needed

    //  OTHER
    #define HAS_BOARD_SLEEP                 // ecoMode 2 of each beacon: board sleeps and BLE is off
    #define HAS_BQ27220                     // I2C fuel gauge, there is no battery ADC pin
    #define BOARD_I2C_SDA       13
    #define BOARD_I2C_SCL       14
    #define BOARD_SDCARD_CS     48
    #define BOARD_BOOT_PIN      0
    #define BOARD_MOTOR_PIN     2           // V1.0: motor, V1.1: enable of its driver (DRV2605)
    #define KEYBOARD_LED        42
    #define KEYBOARD_INT        15

#endif
