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

#ifndef POWER_UTILS_H_
#define POWER_UTILS_H_

#include <Arduino.h>
#include "board_pinout.h"
#if defined(HAS_AXP2101) || defined(HAS_AXP192)
    #include "XPowersLib.h"
#else
    #include <Wire.h>
#endif


namespace POWER_Utils {

    #ifdef VEXT_CTRL
        void    vext_ctrl_ON();
        void    vext_ctrl_OFF();
    #endif
    #ifdef HELTEC_WIRELESS_TRACKER
        void    checkVext();        // turns GPS and TFT off when nobody needs them
    #endif

    #ifdef ADC_CTRL
        void    adc_ctrl_ON();
        void    adc_ctrl_OFF();
    #endif

    #if defined(HAS_AXP192) || defined(HAS_AXP2101)
        String  getBatteryInfoCurrent();
        float   getBatteryChargeDischargeCurrent();
        void    handleChargingLed();
    #endif

    bool isCharging();

    void activateGPS();
    void deactivateGPS();

    void activateLoRa();
    void deactivateLoRa();

    void externalPinSetup();

    bool begin(TwoWire &port);
    void setup();

    /*  Before the deep sleep (prepareDeepSleep() of each board), all the digital pins stay as they are:
     *  - module without power: disablePin(), a high level would feed it through its inputs
     *  - module still with power: its pins in their inactive level
     *  - enable pins: off and held   */
    void disablePin(int pin);

    void lowerCpuFrequency();
    void shutdown();

}

#endif
