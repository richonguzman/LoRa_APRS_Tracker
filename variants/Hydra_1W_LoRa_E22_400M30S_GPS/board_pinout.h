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

    //  LoRa Radio
    #define HAS_SX1262          // E22-400M30S on this board reports "SX1261" chip type, so SX1268 class is not detected
    #define HAS_1W_LORA
    #define HAS_TCXO
    #define RADIO_TCXO_VOLTAGE  1.8
    #define RADIO_SCLK_PIN      5
    #define RADIO_MISO_PIN      19
    #define RADIO_MOSI_PIN      27
    #define RADIO_CS_PIN        18
    #define RADIO_RST_PIN       23
    #define RADIO_DIO1_PIN      33
    #define RADIO_BUSY_PIN      32
    #define RADIO_RXEN          14
    #define RADIO_TXEN          13

    //  Display
    #undef  OLED_SDA
    #undef  OLED_SCL
    #undef  OLED_RST

    #define OLED_SDA            21
    #define OLED_SCL            22
    #define OLED_RST            -1

    //  GPS
    #define HAS_GPS_CTRL
    #define GPS_RX              12
    #define GPS_TX              15
    #define GPS_VCC             4       // GPS_PWR on the schematic: only the GPS, off until the firmware turns it on
    #define GPS_VCC_ON          HIGH

    //  OTHER
    #define BUTTON_PIN          39
    #define BATTERY_PIN         35

    #define HAS_BT_CLASSIC

#endif