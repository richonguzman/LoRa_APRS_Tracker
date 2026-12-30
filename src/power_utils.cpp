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

#include <driver/gpio.h>
#include <SPI.h>
#include "notification_utils.h"
#include "configuration.h"
#include "battery_utils.h"
#include "board_pinout.h"
#include "power_utils.h"
#include "lora_utils.h"
#include "ble_utils.h"
#include "gps_utils.h"
#include "display.h"
#include "logger.h"
#ifdef HAS_EPAPER
#include "epaper_board.h"
#include "bq_power.h"
#include "epaper_ui.h"
#endif
#ifdef THINKNODE_M5
#include "thinknode_m5_board.h"
#endif


#if !defined(TTGO_T_Beam_S3_SUPREME_V3) && !defined(HELTEC_WIRELESS_TRACKER) && !defined(TTGO_T_BEAM_BPF)
    #define I2C_SDA 21
    #define I2C_SCL 22
    #define IRQ_PIN 35
#endif

#ifdef TTGO_T_Beam_S3_SUPREME_V3
    #define I2C0_SDA 17
    #define I2C0_SCL 18
    #define I2C1_SDA 42
    #define I2C1_SCL 41
    #define IRQ_PIN  40
#endif

#ifdef TTGO_T_BEAM_BPF
    #define I2C_SDA 8
    #define I2C_SCL 9
    #define IRQ_PIN 4
#endif

#ifdef HAS_AXP192
    XPowersAXP192 PMU;
#endif
#ifdef HAS_AXP2101
    XPowersAXP2101 PMU;
#endif

extern  Configuration                   Config;
extern  logging::Logger                 logger;
extern  bool                            gpsIsActive;
#ifdef GPS_VCC
    extern  HardwareSerial              gpsSerial;
#endif

bool    pmuInterrupt;
bool    disableGPS;
#ifdef TTGO_T_Beam_S3_SUPREME_V3
    bool    gpsHasStandby   = false;        // L76K found: it sleeps with its pin instead of losing its power
#endif

String  batteryChargeDischargeCurrent    = "";

#ifdef HELTEC_WIRELESS_TRACKER
    extern  int         menuDisplay;
    extern  bool        displayState;
    extern  uint32_t    displayTime;
    bool    vextIsOn    = false;
#endif


namespace POWER_Utils {

    #ifdef VEXT_CTRL
        void vext_ctrl_ON() {
            #ifdef HELTEC_WIRELESS_TRACKER
                vextIsOn = true;
            #endif
            #if defined(HELTEC_V3_GPS) || defined(HELTEC_V3_TNC) || defined(HELTEC_WIRELESS_TRACKER) || defined(HELTEC_WSL_V3_GPS_DISPLAY) || defined(HELTEC_WSL_V3_TNC)
                digitalWrite(VEXT_CTRL, HIGH);
            #endif
            #if defined(HELTEC_V3_2_GPS) || defined(HELTEC_V3_2_TNC)
                digitalWrite(VEXT_CTRL, LOW);
            #endif
        }

        void vext_ctrl_OFF() {
            #ifdef HELTEC_WIRELESS_TRACKER
                vextIsOn = false;
            #endif
            #if defined(HELTEC_V3_GPS) || defined(HELTEC_V3_TNC) || defined(HELTEC_WIRELESS_TRACKER) || defined(HELTEC_WSL_V3_GPS_DISPLAY) || defined(HELTEC_WSL_V3_TNC)
                digitalWrite(VEXT_CTRL, LOW);
            #endif
            #if defined(HELTEC_V3_2_GPS) || defined(HELTEC_V3_2_TNC)
                digitalWrite(VEXT_CTRL, HIGH);
            #endif
        }
    #endif


    #ifdef HELTEC_WIRELESS_TRACKER
        void checkVext() {
            if (gpsIsActive || !vextIsOn) return;
            // turned on with the button: wait until the user stops using it
            if (displayState && (menuDisplay != 0 || millis() - displayTime < Config.display.timeout * 1000)) return;
            displayPowerOff();
            vext_ctrl_OFF();
        }
    #endif

    #ifdef ADC_CTRL
        void adc_ctrl_ON() {
            #if defined(HELTEC_WIRELESS_TRACKER) || defined(HELTEC_V3_2_GPS) || defined(HELTEC_V3_2_TNC)
                digitalWrite(ADC_CTRL, HIGH);
            #endif
            #if defined(HELTEC_V3_GPS) || defined(HELTEC_V3_TNC) || defined(HELTEC_V2_GPS) || defined(HELTEC_V2_GPS_915) || defined(HELTEC_V2_TNC) || defined(HELTEC_WSL_V3_GPS_DISPLAY) || defined(HELTEC_WSL_V3_TNC)
                digitalWrite(ADC_CTRL, LOW);
            #endif
        }

        void adc_ctrl_OFF() {
            #if defined(HELTEC_WIRELESS_TRACKER) || defined(HELTEC_V3_2_GPS) || defined(HELTEC_V3_2_TNC)
                digitalWrite(ADC_CTRL, LOW);
            #endif
            #if defined(HELTEC_V3_GPS) || defined(HELTEC_V3_TNC) || defined(HELTEC_V2_GPS) || defined(HELTEC_V2_GPS_915) || defined(HELTEC_V2_TNC) || defined(HELTEC_WSL_V3_GPS_DISPLAY) || defined(HELTEC_WSL_V3_TNC)
                digitalWrite(ADC_CTRL, HIGH);
            #endif
        }
    #endif

    #if defined(HAS_AXP192) || defined(HAS_AXP2101)
        void activateMeasurement() {
                PMU.disableTSPinMeasure();
                PMU.enableBattDetection();
                PMU.enableVbusVoltageMeasure();
                PMU.enableBattVoltageMeasure();
                PMU.enableSystemVoltageMeasure();
        }

        void enableChgLed() {
            PMU.setChargingLedMode(XPOWERS_CHG_LED_ON);
        }

        void disableChgLed() {
            PMU.setChargingLedMode(XPOWERS_CHG_LED_OFF);
        }

        void handleChargingLed() {
            if (isCharging()) {
                enableChgLed();
            } else {
                disableChgLed();
            }
        }

        String getBatteryInfoCurrent() {
            return batteryChargeDischargeCurrent;
        }

        float getBatteryChargeDischargeCurrent() {
            #ifdef HAS_AXP192
                if (PMU.isCharging()) {
                    return PMU.getBatteryChargeCurrent();
                }
                return -1.0 * PMU.getBattDischargeCurrent();
            #endif
            #ifdef HAS_AXP2101
                return PMU.getBatteryPercent();
            #endif
        }
    #endif

    bool isCharging() {
        #if defined(HAS_AXP192) || defined(HAS_AXP2101)
            return PMU.isCharging();
        #else
            return 0;
        #endif
    }

    #ifdef GPS_VCC
        void gpsPower(bool on) {
            static uint32_t baud = 0;       // 0 = serial port not started yet
            if (on) {
                digitalWrite(GPS_VCC, GPS_VCC_ON);
                if (baud > 0) gpsSerial.begin(baud, SERIAL_8N1, GPS_TX, GPS_RX);
            } else {
                baud = gpsSerial.baudRate();
                gpsSerial.end();
                pinMode(GPS_RX, INPUT);     // without power its pins must not be driven
                pinMode(GPS_TX, INPUT);
                digitalWrite(GPS_VCC, !GPS_VCC_ON);
            }
        }
    #endif

    void activateGPS() {
        #ifdef HAS_AXP192
            PMU.setLDO3Voltage(3300);
            PMU.enableLDO3();
        #endif

        #ifdef HAS_AXP2101
            #if defined(TTGO_T_Beam_S3_SUPREME_V3) || defined(TTGO_T_BEAM_BPF)
                PMU.setALDO4Voltage(3300);
                PMU.enableALDO4();
            #else
                PMU.setALDO3Voltage(3300);
                PMU.enableALDO3();
            #endif
        #endif
        #ifdef HELTEC_WIRELESS_TRACKER
            vext_ctrl_ON();
        #endif
        #ifdef TTGO_T_DECK_PRO
            TDeckPro_Board::gpsPower(true);
        #endif
        #ifdef THINKNODE_M5
            ThinkNodeM5_Board::gpsPower(true);
        #endif
        #ifdef TTGO_T_Beam_S3_SUPREME_V3
            if (gpsHasStandby) digitalWrite(GPS_WAKEUP, HIGH);
        #endif
        #ifdef TTGO_T_BEAM_1W
            pinMode(GPS_PPS, INPUT);
            digitalWrite(GPS_WAKEUP, HIGH);
        #endif
        #ifdef GPS_VCC
            gpsPower(true);
        #endif
        gpsIsActive = true;
    }

    void deactivateGPS() {
        #ifdef HAS_AXP192
            PMU.disableLDO3();
        #endif

        #ifdef HAS_AXP2101
            #if defined(TTGO_T_Beam_S3_SUPREME_V3)
                if (gpsHasStandby) {
                    digitalWrite(GPS_WAKEUP, LOW);
                } else {
                    PMU.disableALDO4();
                }
            #elif defined(TTGO_T_BEAM_BPF)
                PMU.disableALDO4();
            #else
                PMU.disableALDO3();
            #endif
        #endif
        // HELTEC_WIRELESS_TRACKER: checkVext() turns VEXT off, it powers the TFT too
        #ifdef TTGO_T_DECK_PRO
            TDeckPro_Board::gpsPower(false);
        #endif
        #ifdef THINKNODE_M5
            ThinkNodeM5_Board::gpsPower(false);
        #endif
        #ifdef TTGO_T_BEAM_1W
            digitalWrite(GPS_WAKEUP, LOW);
            pinMode(GPS_PPS, OUTPUT);           // PPS stays high in standby: the green led would be on all the time
            digitalWrite(GPS_PPS, LOW);
        #endif
        #ifdef GPS_VCC
            gpsPower(false);
        #endif
        gpsIsActive = false;
    }

    void activateLoRa() {
        #ifdef HAS_AXP192
            PMU.setLDO2Voltage(3300);
            PMU.enableLDO2();
        #endif

        #ifdef HAS_AXP2101
            #ifdef TTGO_T_Beam_S3_SUPREME_V3
                PMU.setALDO3Voltage(3300);
                PMU.enableALDO3();
            #elif !defined(TTGO_T_BEAM_BPF)     // BPF: LoRa powered from VBAT/VBUS and enabled with RADIO_VCC_PIN
                PMU.setALDO2Voltage(3300);
                PMU.enableALDO2();
            #endif
        #endif
    }

    void deactivateLoRa() {
        #ifdef HAS_AXP192
            PMU.disableLDO2();
        #endif

        #ifdef HAS_AXP2101
            #ifdef TTGO_T_Beam_S3_SUPREME_V3
                PMU.disableALDO3();
            #elif !defined(TTGO_T_BEAM_BPF)
                PMU.disableALDO2();
            #endif
        #endif
    }

    void externalPinSetup() {
        if (Config.notification.buzzerActive && Config.notification.buzzerPinTone >= 0 && Config.notification.buzzerPinVcc >= 0) {
            pinMode(Config.notification.buzzerPinTone, OUTPUT);
            pinMode(Config.notification.buzzerPinVcc, OUTPUT);
            if (Config.notification.bootUpBeep) NOTIFICATION_Utils::start();
        } else if (Config.notification.buzzerActive && (Config.notification.buzzerPinTone < 0 || Config.notification.buzzerPinVcc < 0)) {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "PINOUT", "Buzzer Pins not defined");
            while (1);
        }

        #ifdef RPC_MicroTracker
            Config.notification.ledTxPin = LED_TX;
            pinMode(Config.notification.ledTxPin, OUTPUT);
            digitalWrite(Config.notification.ledTxPin, HIGH);
        #else
            if (Config.notification.ledTx && Config.notification.ledTxPin >= 0) {
                pinMode(Config.notification.ledTxPin, OUTPUT);
            } else if (Config.notification.ledTx && Config.notification.ledTxPin < 0) {
                logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "PINOUT", "Led Tx Pin not defined");
                while (1);
            }
        #endif

        #ifdef RPC_MicroTracker
            Config.notification.ledMessagePin = LED_RX;
            pinMode(Config.notification.ledMessagePin, OUTPUT);
            digitalWrite(Config.notification.ledMessagePin, HIGH);
        #elif !defined(THINKNODE_M5)
            if (Config.notification.ledMessage && Config.notification.ledMessagePin >= 0) {
                pinMode(Config.notification.ledMessagePin, OUTPUT);
            } else if (Config.notification.ledMessage && Config.notification.ledMessagePin < 0) {
                logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "PINOUT", "Led Message Pin not defined");
                while (1);
            }
        #endif

        if (Config.notification.ledFlashlight && Config.notification.ledFlashlightPin >= 0) {
            pinMode(Config.notification.ledFlashlightPin, OUTPUT);
        } else if (Config.notification.ledFlashlight && Config.notification.ledFlashlightPin < 0) {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "PINOUT", "Led Flashlight Pin not defined");
            while (1);
        }

        if (Config.ptt.active && Config.ptt.io_pin >= 0) {
            pinMode(Config.ptt.io_pin, OUTPUT);
            digitalWrite(Config.ptt.io_pin, Config.ptt.reverse ? HIGH : LOW);
        } else if (Config.ptt.active && Config.ptt.io_pin < 0) {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "PINOUT", "PTT Pin not defined");
            while (1);
        }
        #ifdef RPC_MicroTracker
            pinMode(LED_BT, OUTPUT);        // Led BT/BLE
            digitalWrite(LED_BT, HIGH);
            pinMode(LED_WIFI, OUTPUT);      // Led WiFI
            digitalWrite(LED_WIFI, HIGH);
        #endif
    }

    bool begin(TwoWire &port) {
        #if !defined(HAS_AXP192) && !defined(HAS_AXP2101)
            return true; // no powerManagment chip for this boards (only a few measure battery voltage).
        #endif

        #ifdef HAS_AXP192
            bool result = PMU.begin(Wire, AXP192_SLAVE_ADDRESS, I2C_SDA, I2C_SCL);
            if (result) {
                PMU.disableDC2();
                PMU.disableLDO2();
                PMU.disableLDO3();
                PMU.setDC1Voltage(3300);
                PMU.enableDC1();
                PMU.setProtectedChannel(XPOWERS_DCDC3);
                PMU.disableIRQ(XPOWERS_AXP192_ALL_IRQ);
            }
            return result;
        #endif

        #ifdef HAS_AXP2101
            #ifdef TTGO_T_Beam_S3_SUPREME_V3
                bool result = PMU.begin(Wire1, AXP2101_SLAVE_ADDRESS, I2C1_SDA, I2C1_SCL);
            #else
                bool result = PMU.begin(Wire, AXP2101_SLAVE_ADDRESS, I2C_SDA, I2C_SCL);
            #endif
            if (result) {
                PMU.disableDC2();
                PMU.disableDC3();
                PMU.disableDC4();
                PMU.disableDC5();
                #ifndef TTGO_T_Beam_S3_SUPREME_V3
                    PMU.disableALDO1();
                    #ifndef TTGO_T_BEAM_BPF
                        PMU.disableALDO4();     // BPF: ALDO4 = GPS (handled by activateGPS/deactivateGPS)
                    #endif
                #endif
                PMU.disableBLDO1();
                PMU.disableBLDO2();
                PMU.disableDLDO1();
                PMU.disableDLDO2();
                PMU.setDC1Voltage(3300);
                PMU.enableDC1();
                #ifdef TTGO_T_Beam_S3_SUPREME_V3
                    PMU.setALDO1Voltage(3300);      // BME280, QMC6310, QMI8658, OLED
                    PMU.enableALDO1();
                    PMU.setALDO2Voltage(3300);      // sensors/OLED I2C + RTC PCF8563 (must stay on)
                    PMU.enableALDO2();
                #endif
                PMU.setButtonBatteryChargeVoltage(3300);
                PMU.enableButtonBatteryCharge();
                PMU.disableIRQ(XPOWERS_AXP2101_ALL_IRQ);
            }
            return result;
        #endif
    }

    void setup() {
        #ifdef NO_WEB_CONFIG
            Config.wifiAP.active                = false;    // all the configuration is done on the screen
        #endif
        #ifdef HAS_EPAPER
            Config.simplifiedTrackerMode        = false;
            // no led, buzzer or PTT here: their default pins belong to other parts of these boards (LoRa, e-paper, I2C...)
            Config.notification.ledTx           = false;
            Config.notification.ledMessage      = false;
            Config.notification.ledFlashlight   = false;
            Config.notification.buzzerActive    = false;
            Config.ptt.active                   = false;
        #endif
        #ifdef THINKNODE_M5
            // default pins of leds and PTT belong to the GPS, I2C, LoRa and second button of this board
            // led of messages: always the blue one of its I/O expander, the pin of the configuration is not used
            Config.notification.ledTx           = false;
            Config.notification.ledFlashlight   = false;
            Config.ptt.active                   = false;
            Config.notification.buzzerPinTone   = BUZZER_PIN;
            Config.notification.buzzerPinVcc    = BUZZER_PIN;   // its buzzer has no power pin
        #endif

        #ifdef HAS_NO_GPS
            disableGPS = true;
        #else
            if (Config.wifiAP.active) {
                disableGPS = true;
            } else {
                disableGPS = Config.disableGPS;
            }
        #endif

        #ifdef HAS_AXP192
            Wire.begin(SDA, SCL);
            if (begin(Wire)) {
                logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "AXP192", "init done!");
            } else {
                logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "AXP192", "init failed!");
            }
            activateLoRa();
            if (disableGPS) {
                deactivateGPS();
            } else {
                activateGPS();
            }
            activateMeasurement();
            PMU.setChargerTerminationCurr(XPOWERS_AXP192_CHG_ITERM_LESS_10_PERCENT);
            PMU.setChargeTargetVoltage(XPOWERS_AXP192_CHG_VOL_4V2);
            PMU.setChargerConstantCurr(XPOWERS_AXP192_CHG_CUR_780MA);
            PMU.setSysPowerDownVoltage(2600);
        #endif

        #ifdef HAS_AXP2101
            bool beginStatus = false;
            #ifdef TTGO_T_Beam_S3_SUPREME_V3
                Wire1.begin(I2C1_SDA, I2C1_SCL);
                Wire.begin(I2C0_SDA, I2C0_SCL);
                if (begin(Wire1)) beginStatus = true;
            #else
                Wire.begin(SDA, SCL);
                if (begin(Wire)) beginStatus = true;
            #endif
            if (beginStatus) {
                logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "AXP2101", "init done!");
            } else {
                logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "AXP2101", "init failed!");
            }
            activateLoRa();
            if (disableGPS) {
                deactivateGPS();
            } else {
                activateGPS();
            }
            activateMeasurement();
            PMU.setPrechargeCurr(XPOWERS_AXP2101_PRECHARGE_200MA);
            PMU.setChargerTerminationCurr(XPOWERS_AXP2101_CHG_ITERM_25MA);
            PMU.setChargeTargetVoltage(XPOWERS_AXP2101_CHG_VOL_4V2);
            PMU.setChargerConstantCurr(XPOWERS_AXP2101_CHG_CUR_800MA);
            PMU.setSysPowerDownVoltage(2600);
        #endif

        #ifdef BATTERY_PIN
            pinMode(BATTERY_PIN, INPUT);
        #endif

        #ifdef VEXT_CTRL
            pinMode(VEXT_CTRL,OUTPUT);
            vext_ctrl_ON();
        #endif

        #ifdef ADC_CTRL
            pinMode(ADC_CTRL, OUTPUT);
        #endif

        #ifdef HELTEC_WIRELESS_TRACKER
            Wire.begin(BOARD_I2C_SDA, BOARD_I2C_SCL);
        #endif

        #if defined(HELTEC_V3_GPS) || defined(HELTEC_V3_TNC) || defined(HELTEC_V3_2_GPS) || defined(HELTEC_V3_2_TNC) || defined(HELTEC_WSL_V3_GPS_DISPLAY) || defined(HELTEC_WSL_V3_TNC)
            Wire1.begin(BOARD_I2C_SDA, BOARD_I2C_SCL);
        #endif

        #if defined(TTGO_T_DECK_GPS) || defined(TTGO_T_DECK_PLUS)
            pinMode(BOARD_POWERON, OUTPUT);
            digitalWrite(BOARD_POWERON, HIGH);

            pinMode(BOARD_SDCARD_CS, OUTPUT);
            pinMode(RADIO_CS_PIN, OUTPUT);
            pinMode(TFT_CS, OUTPUT);

            digitalWrite(BOARD_SDCARD_CS, HIGH);
            digitalWrite(RADIO_CS_PIN, HIGH);
            digitalWrite(TFT_CS, HIGH);

            delay(500);
            Wire.begin(BOARD_I2C_SDA, BOARD_I2C_SCL);
        #endif

        #ifdef HAS_EPAPER
            EPAPER_Board::begin();
        #endif
        #ifdef THINKNODE_M5
            ThinkNodeM5_Board::begin();
        #endif
    }

    void disablePin(int pin) {              // no input, output, pull-up or interrupt (as in LoRa_APRS_NRF52840_Tracker)
        gpio_config_t config    = {};
        config.pin_bit_mask     = 1ULL << pin;
        config.mode             = GPIO_MODE_DISABLE;
        config.pull_up_en       = GPIO_PULLUP_DISABLE;
        config.pull_down_en     = GPIO_PULLDOWN_DISABLE;
        config.intr_type        = GPIO_INTR_DISABLE;
        gpio_config(&config);
    }

    void lowerCpuFrequency() {
        if (setCpuFrequencyMhz(80)) {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_DEBUG, "Main", "CPU frequency set to 80MHz");
        } else {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "Main", "CPU frequency unchanged");
        }
    }

    void shutdown() {
        delay(3000);
        logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "Main", "SHUTDOWN !!!");
        #if defined(HAS_AXP192) || defined(HAS_AXP2101)
            if (Config.notification.shutDownBeep) NOTIFICATION_Utils::shutDownBeep();
            displayToggle(false);
            PMU.shutdown();
        #else
            if (Config.bluetooth.active && Config.bluetooth.useBLE) {
                BLE_Utils::stop();
            } /*else {
                // turn off BT classic ???
            }*/

            #ifdef VEXT_CTRL
                vext_ctrl_OFF();
            #endif

            #ifdef ADC_CTRL
                adc_ctrl_OFF();
            #endif

            #if defined(TTGO_T_DECK_GPS) || defined(TTGO_T_DECK_PLUS)
                digitalWrite(BOARD_POWERON, LOW);
            #endif

            #if defined(TTGO_T_BEAM_1W)
                digitalWrite(FAN_CTRL_PIN, LOW);
            #endif

            #if defined(T5S3_EPAPER)
                const bool usbConnected = T5S3_Board::usbConnected();
                EPAPER_UI::showPoweredOff(usbConnected ? "BOOT" : "PWR");
            #elif defined(HAS_EPAPER)
                EPAPER_UI::showPoweredOff("BOOT");
            #elif defined(THINKNODE_M5)
                displayShow("POWER OFF", "To turn it on press", "the lower side button");
            #endif

            LoRa_Utils::sleepRadio();
            displayToggle(false);       // boards without PMU: screen would keep the last frame (e.g. "<<< TX >>>") during deep sleep

            #ifdef T5S3_EPAPER
                if (!usbConnected) {
                    BQ_Power::batteryOff();
                    logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "Main", "Battery not disconnected: deep sleep");
                    EPAPER_UI::showPoweredOff("BOOT");
                }
            #endif

            // No timer: the board sleeps until RESET or its wake up button. With one it would start alone and drain the battery.
            // Only as reference, to wake up after 30 days:
            // long DEEP_SLEEP_TIME_SEC = 2592000; // 30 days
            // esp_sleep_enable_timer_wakeup(1000000ULL * DEEP_SLEEP_TIME_SEC);
            delay(500);
            #ifdef HAS_EPAPER
                EPAPER_Board::prepareDeepSleep();
            #endif
            #ifdef THINKNODE_M5
                ThinkNodeM5_Board::prepareDeepSleep();
            #endif
            esp_deep_sleep_start();
        #endif
    }

}