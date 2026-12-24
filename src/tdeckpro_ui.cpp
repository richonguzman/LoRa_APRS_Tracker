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

#include <APRSPacketLib.h>
#include <TinyGPS++.h>
#include <logger.h>
#include <SPI.h>
#include <gdeq/GxEPD2_310_GDEQ031T10.h>
#include <M5GFX.h>
#include "configuration.h"
#include "battery_utils.h"
#include "tdeckpro_board.h"
#include "epaper_ui.h"
#include "bq_power.h"
#include "msg_utils.h"
#include "display.h"
#include "TimeLib.h"
#include "utils.h"

// First stage of this board: status screen to test the hardware. BOOT button = send beacon

#define SCREEN_W            240
#define SCREEN_H            320
#define HEADER_H            28
#define MARGIN              8
#define FULL_REFRESH_EVERY  15          // partial refreshes leave some ghosting
#define STATUS_INTERVAL     10000       // min time between refreshes of the status screen
#define NOTICE_TIME         5000
#define BLACK_              0x000000u    // rgb888
#define WHITE_              0xFFFFFFu

extern Configuration            Config;
extern Beacon                   *currentBeacon;
extern logging::Logger          logger;
extern TinyGPSPlus              gps;
extern LoraType                 *currentLoRaType;
extern uint8_t                  loraIndex;
extern uint8_t                  myBeaconsIndex;
extern uint32_t                 lastTxTime;
extern bool                     disableGPS;
extern bool                     sendUpdate;
extern String                   versionNumber;

GxEPD2_310_GDEQ031T10   *panel          = nullptr;      // created when the board revision (reset pin) is known
M5Canvas                canvas;

bool        uiStarted           = false;
bool        bootButtonHeld      = false;
uint8_t     partialRefreshes    = FULL_REFRESH_EVERY;   // first one is full
uint32_t    lastDraw            = 0;
uint32_t    noticeTime          = 0;
String      notice              = "";
String      drawnData           = "";
String      devicesFound        = "";


namespace EPAPER_UI {

    void present() {
        if (panel == nullptr || canvas.getBuffer() == nullptr) return;
        const uint8_t *image    = static_cast<const uint8_t*>(canvas.getBuffer());      // 1 bit per pixel, 1 = white
        const bool full         = partialRefreshes >= FULL_REFRESH_EVERY;
        if (full) {
            panel->writeImageForFullRefresh(image, 0, 0, SCREEN_W, SCREEN_H);
        } else {
            panel->writeImage(image, 0, 0, SCREEN_W, SCREEN_H);
        }
        panel->refresh(!full);
        panel->writeImageAgain(image, 0, 0, SCREEN_W, SCREEN_H);        // reference for the next partial refresh
        panel->powerOff();
        partialRefreshes        = full ? 0 : partialRefreshes + 1;
        lastDraw                = millis();
    }

    void text(const String& value, int x, int y, const lgfx::IFont* font, lgfx::textdatum_t datum = lgfx::textdatum_t::middle_left, uint32_t color = BLACK_) {
        canvas.setFont(font);
        canvas.setTextColor(color);
        canvas.setTextDatum(datum);
        canvas.drawString(value.c_str(), x, y);
    }

    void wrappedText(const String& value, int x, int y, int width, int lineHeight, int maxLines, const lgfx::IFont* font) {
        canvas.setFont(font);
        String pending = value;
        for (int line = 0; line < maxLines && pending.length() > 0; line++) {
            size_t length = pending.length();
            while (length > 1 && canvas.textWidth(pending.substring(0, length).c_str()) > width) length--;
            if (length < pending.length()) {
                int space = pending.lastIndexOf(' ', length);
                if (space > 0) length = space;
            }
            text(pending.substring(0, length), x, y + line * lineHeight, font);
            pending = pending.substring(length);
            pending.trim();
        }
    }

    void header(const String& title) {
        canvas.fillScreen(WHITE_);
        canvas.fillRect(0, 0, SCREEN_W, HEADER_H, BLACK_);
        text(title, MARGIN, HEADER_H / 2, &fonts::FreeSansBold9pt7b, lgfx::textdatum_t::middle_left, WHITE_);
    }

    void line(int number, const String& name, const String& value) {
        const int y = 84 + number * 21;
        text(name, MARGIN, y, &fonts::FreeSansBold9pt7b);
        text(value, 84, y, &fonts::FreeSans9pt7b);
    }

    String getStatus() {            // the screen is only refreshed if some of this changes
        String data = MSG_Utils::getLastHeardTracker() + "," + String(MSG_Utils::getNumAPRSMessages()) + "," + BATTERY_Utils::getBatteryInfoVoltage();
        data += "," + String(lastTxTime == 0 ? 0 : (millis() - lastTxTime) / 60000 + 1) + "," + String(gps.satellites.value()) + "," + String(minute());
        if (gps.location.isValid()) data += "," + String(gps.location.lat(), 4) + "," + String(gps.location.lng(), 4);
        return data + notice;
    }

    void drawStatus() {
        drawnData = getStatus();
        header("LoRa APRS Tracker");
        text(currentBeacon->callsign, MARGIN, 52, &fonts::FreeSansBold18pt7b);
        if (disableGPS) {
            line(0, "GPS", "off");
        } else if (gps.charsProcessed() < 10) {
            line(0, "GPS", "no data received");
        } else if (!gps.location.isValid()) {
            line(0, "GPS", "searching, " + String(gps.satellites.value()) + " sat");
        } else {
            line(0, "GPS", String(gps.location.lat(), 3) + " " + String(gps.location.lng(), 3));
        }
        line(1, "Time",     Utils::createTimeString(now()).substring(0, 5) + " UTC");
        line(2, "LoRa",     "F" + String(loraIndex + 1) + "  " + String(currentLoRaType->frequency / 1000000.0, 3));
        line(3, "Last Rx",  MSG_Utils::getLastHeardTracker());
        line(4, "Last Tx",  lastTxTime == 0 ? String("---") : String((millis() - lastTxTime) / 60000) + " min ago");
        line(5, "Msgs",     String(MSG_Utils::getNumAPRSMessages()));
        line(6, "Battery",  BATTERY_Utils::getBatteryInfoVoltage() + " V  " + String(BQ_Power::batteryCurrent()) + " mA");
        line(7, "Board",    String(TDeckPro_Board::isV11() ? "V1.1" : "V1.0") + "  v" + versionNumber);
        canvas.drawFastHLine(MARGIN, 250, SCREEN_W - 2 * MARGIN, BLACK_);
        wrappedText(notice != "" ? notice : devicesFound, MARGIN, 262, SCREEN_W - 2 * MARGIN, 16, 3, &fonts::Font2);
        text("BOOT = send beacon", SCREEN_W / 2, 311, &fonts::Font2, lgfx::textdatum_t::middle_center);
        present();
    }

    void bootMessage(const String& title, const String* const lines[], int count) {
        header(title);
        int y = 60;
        for (int i = 0; i < count; i++) {
            String value = *lines[i];
            value.trim();
            if (value == "") continue;
            text(value, SCREEN_W / 2, y, &fonts::FreeSans9pt7b, lgfx::textdatum_t::middle_center);
            y += 26;
        }
        present();
    }

    void centered(const String& value, int y, const lgfx::IFont* font) {
        text(value, SCREEN_W / 2, y, font, lgfx::textdatum_t::middle_center);
    }

    void bootScreen(const String& version) {
        const String& callsign = Config.beacons[myBeaconsIndex].callsign;
        canvas.fillScreen(WHITE_);
        centered("LoRa APRS", 62, &fonts::FreeSansBold18pt7b);
        centered("Tracker", 98, &fonts::FreeSansBold18pt7b);
        canvas.drawFastHLine(60, 126, SCREEN_W - 120, BLACK_);
        if (APRSPacketLib::checkNocall(callsign)) {
            centered("NO CALLSIGN", 164, &fonts::FreeSansBold12pt7b);
        } else {
            centered(callsign, 164, &fonts::FreeSansBold18pt7b);
        }
        centered("by CE2RXU", 270, &fonts::FreeSansBold9pt7b);
        centered("v" + versionNumber + "  " + version, 296, &fonts::FreeSans9pt7b);
        partialRefreshes = FULL_REFRESH_EVERY;
        present();
    }

    void webConfigScreen(const String& network, const String& password, const String& address) {
        header("Setup from your phone");
        text("1. Join this WiFi:", MARGIN, 54, &fonts::FreeSansBold9pt7b);
        text(network, 28, 82, &fonts::FreeSansBold12pt7b);
        text("Password:", 28, 112, &fonts::FreeSans9pt7b);
        text(password == "1234567890" ? password : String("(your own)"), 28, 138, &fonts::FreeSansBold12pt7b);     // only the default one is shown
        text("2. Open in the browser:", MARGIN, 186, &fonts::FreeSansBold9pt7b);
        text(address, 28, 214, &fonts::FreeSansBold12pt7b);
        text("3. Set your callsign", MARGIN, 262, &fonts::FreeSansBold9pt7b);
        text("and save", 28, 284, &fonts::FreeSansBold9pt7b);
        partialRefreshes = FULL_REFRESH_EVERY;
        present();
    }

    void showNotice(const String& value) {
        notice      = value;
        noticeTime  = millis();
    }

    void begin() {
        panel = new GxEPD2_310_GDEQ031T10(EPD_CS, EPD_DC, TDeckPro_Board::isV11() ? EPD_RST_V11 : -1, EPD_BUSY);
        panel->selectSPI(SPI, SPISettings(4000000, MSBFIRST, SPI_MODE0));       // same bus as LoRa
        panel->init(0, true, 20, false);
        canvas.setColorDepth(1);
        if (canvas.createSprite(SCREEN_W, SCREEN_H) == nullptr) logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "TDeckPro", "No memory for the display");
        canvas.setTextWrap(false);
    }

    void start() {
        struct Device { uint8_t address; const char* name; };
        const Device devices[] = {{0x34, "Keyboard"}, {0x1A, "Touch"}, {0x55, "Battery gauge"}, {0x6B, "Charger"}, {0x28, "Gyroscope"}, {0x23, "Light sensor"}};
        for (const Device& device : devices) {
            const bool found = TDeckPro_Board::deviceFound(device.address);
            if (found) devicesFound += (devicesFound == "" ? "Found: " : ", ") + String(device.name);
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "TDeckPro", "0x%02X %s: %s", device.address, device.name, found ? "found" : "not found");
        }
        uiStarted       = true;
        currentBeacon   = &Config.beacons[myBeaconsIndex];
        BATTERY_Utils::monitor();
        drawStatus();
    }

    void loop() {
        const bool pressed = TDeckPro_Board::bootButtonPressed();
        if (pressed && !bootButtonHeld) {
            sendUpdate = true;
            showNotice(gps.location.isValid() ? "Sending beacon" : "Beacon goes out when GPS has a position");
        }
        bootButtonHeld = pressed;
        if (notice != "" && millis() - noticeTime > NOTICE_TIME) notice = "";
        const uint32_t interval = notice != "" ? 1000 : STATUS_INTERVAL;
        if (millis() - lastDraw > interval && getStatus() != drawnData) drawStatus();
    }

    // next stages of this board
    void sleepIfPossible() {}
    void stationHeard(const APRSPacket& packet) {}
    void messageReceived(const String& sender, const String& message) {}

    void weatherReceived(const String& place, const String& summary, const String& temperature, const String& pressure, const String& humidity, const String& wind) {
        showNotice(place + ": " + summary + ", " + temperature + ", " + pressure + ", " + humidity + ", " + wind);
    }

    void showPoweredOff() {
        const String line1 = "Powered off";
        const String line2 = "Press BOOT to start";
        const String* const lines[] = {&line1, &line2};
        partialRefreshes = FULL_REFRESH_EVERY;
        bootMessage("LoRa APRS Tracker", lines, 2);
    }

}


// ---------------------------------------------------------------- display.h: messages from the rest of the firmware

void displaySetup() {
    EPAPER_UI::begin();
}

void displayToggle(bool toggle) {}

void displayShow(const String& header, const String& line1, const String& line2, const String& line3, const String& line4, const String& line5, int wait) {
    const String* const lines[] = {&line1, &line2, &line3, &line4, &line5};
    String message = header;
    message.trim();
    if (!uiStarted) {
        EPAPER_UI::bootMessage(message, lines, 5);
        delay(min(wait, 1500));
        return;
    }
    for (const String* line : lines) {
        String value = *line;
        value.trim();
        if (value != "") message += (message == "" ? "" : "  ") + value;
    }
    EPAPER_UI::showNotice(message);     // it does not stop the tracker
}

void displayShow(const String& header, const String& line1, const String& line2, int wait) {
    displayShow(header, line1, line2, "", "", "", wait);
}

void startupScreen(uint8_t index, const String& version) {
    EPAPER_UI::bootScreen(version);
    delay(3000);
    logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "Main", "RichonGuzman (CE2RXU) --> LoRa APRS Tracker/Station");
    logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "Main", "Version: %s", version.c_str());
}

#endif
