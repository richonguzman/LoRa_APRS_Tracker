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

#include <logger.h>
#include <WiFi.h>
#include "configuration.h"
#include "web_utils.h"
#include "display.h"
#ifdef TTGO_T_DECK_PRO
#include "epaper_ui.h"
#endif

extern      Configuration       Config;
extern      logging::Logger     logger;

uint32_t    noClientsTime        = 0;


namespace WIFI_Utils {

    void logClient(WiFiEvent_t event) {     // to know in which step a phone fails to connect
        const char* step = nullptr;
        if (event == ARDUINO_EVENT_WIFI_AP_STACONNECTED)    step = "Client joined";
        if (event == ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED)   step = "Client got its IP";
        if (event == ARDUINO_EVENT_WIFI_AP_STADISCONNECTED) step = "Client left";
        if (step != nullptr) logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "WiFi", "%s", step);
    }

    void startAutoAP() {
        WiFi.onEvent(logClient);
        WiFi.mode(WIFI_MODE_NULL);
        WiFi.mode(WIFI_AP);
        const bool started = WiFi.softAP("LoRaTracker-AP", Config.wifiAP.password);
        logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "WiFi", "AP %s, password of %d characters", started ? "started" : "FAILED", Config.wifiAP.password.length());
        #ifdef WIFI_AP_TX_POWER
            if (!WiFi.setTxPower(WIFI_AP_TX_POWER)) logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "WiFi", "Tx power not changed");
        #endif
        #ifdef RPC_MicroTracker
            digitalWrite(15, LOW);    // Led WiFI
        #endif
    }

    void checkIfWiFiAP() {
        if (Config.wifiAP.active || Config.beacons[0].callsign == "NOCALL-7"){
            #ifdef TTGO_T_DECK_PRO
                EPAPER_UI::webConfigScreen("LoRaTracker-AP", Config.wifiAP.password, "192.168.4.1");
            #else
                displayShow(" LoRa APRS", "    ** WEB-CONF **","", "WiFiAP:LoRaTracker-AP", "IP    :   192.168.4.1","");
            #endif
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "Main", "WebConfiguration Started!");
            startAutoAP();
            WEB_Utils::setup();
            while (true) {
                delay(50);
                #ifdef TTGO_T_DECK_PRO
                    if (EPAPER_UI::leaveWebConfig()) {
                        logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "Main", "WebConfiguration Stopped!");
                        WiFi.softAPdisconnect(true);
                        if (Config.wifiAP.active) {     // GPS was not started
                            Config.wifiAP.active = false;
                            Config.writeFile();
                            ESP.restart();
                        }
                        break;
                    }
                #endif
                if (WiFi.softAPgetStationNum() > 0) {
                    noClientsTime = 0;
                } else {
                    if (noClientsTime == 0) {
                        noClientsTime = millis();
                    } else if ((millis() - noClientsTime) > 2 * 60 * 1000) {
                        logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "Main", "WebConfiguration Stopped!");
                        displayShow("", "", "  STOPPING WiFi AP", 2000);
                        #ifdef RPC_MicroTracker
                            digitalWrite(15, HIGH);    // Led WiFI
                        #endif
                        Config.wifiAP.active = false;
                        Config.writeFile();
                        WiFi.softAPdisconnect(true);
                        ESP.restart();
                    }
                }
            }
        } else {
            WiFi.mode(WIFI_OFF);
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_DEBUG, "Main", "WiFi controller stopped");
        }
    }
}