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
#include <Preferences.h>
#include <functional>
#include <TinyGPS++.h>
#include <logger.h>
#include <vector>
#include <SPI.h>
#include <gdeq/GxEPD2_310_GDEQ031T10.h>
#include <M5GFX.h>
#include "configuration.h"
#include "tdeckpro_board.h"
#include "tdeckpro_input.h"
#include "battery_utils.h"
#include "power_utils.h"
#include "epaper_ui.h"
#include "epaper_data.h"
#include "bq_power.h"
#include "msg_utils.h"
#include "display.h"
#include "TimeLib.h"
#include "utils.h"

// Same screens as the T5S3 E-Paper (epaper_ui.cpp), designed for 240x320 and with a real keyboard

#define SCREEN_W            240
#define SCREEN_H            320
#define HEADER_H            28
#define MARGIN              8
#define ROW_H               36
#define ROWS_PER_PAGE       8
#define MESSAGE_ROW_H       42
#define MESSAGES_PER_PAGE   6
#define INFO_ROW_H          21
#define APRS_MSG_MAX        67
#define FULL_REFRESH_EVERY  15          // partial refreshes leave some ghosting
#define LIVE_INTERVAL       10000       // min time between refreshes of the screens with changing data
#define TOAST_TIME          4000
#define TEST_BOX            30
#define GPS_WINDOW_MAX      1500        // max time awake waiting for a fresh GPS position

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
extern bool                     digipeaterActive;
extern bool                     bluetoothActive;
extern bool                     operationDone;
extern bool                     transmitFlag;
extern String                   versionNumber;
extern String                   versionDate;
extern std::vector<String>      loadedAPRSMessages;
extern const char*              symbolArray[];
extern int                      symbolArraySize;
extern const uint8_t            *symbolsAPRS[];

GxEPD2_310_GDEQ031T10   *panel          = nullptr;      // created when the board revision (reset pin) is known
M5Canvas                canvas;
uint8_t                 partialRefreshes = FULL_REFRESH_EVERY;      // first one is full
uint32_t                shownImage      = 0;            // hash of what the display shows

const lgfx::IFont* const FONT_TEXT      = &fonts::FreeSans9pt7b;
const lgfx::IFont* const FONT_BOLD      = &fonts::FreeSansBold9pt7b;
const lgfx::IFont* const FONT_BIG       = &fonts::FreeSansBold12pt7b;
const lgfx::IFont* const FONT_HUGE      = &fonts::FreeSansBold18pt7b;


// ---------------------------------------------------------------- state

enum Screen {
    SCREEN_LAUNCHER, SCREEN_SETTINGS, SCREEN_TEST, SCREEN_APP2, SCREEN_APP3, SCREEN_APP4, SCREEN_APRS, SCREEN_APRS_MENU, SCREEN_CONFIG,
    SCREEN_MESSAGES, SCREEN_MESSAGE_LIST, SCREEN_MESSAGE, SCREEN_THURSDAY, SCREEN_EDITOR, SCREEN_CONFIRM,
    SCREEN_STATIONS, SCREEN_STATION, SCREEN_REPORTS, SCREEN_REPORT
};

struct Button {
    int16_t x, y, w, h;
    std::function<void()> action;
};

struct Item {
    String  label;
    String  value;
    std::function<void()> action;       // nullptr = only information
};

struct Editor {
    String  title;
    String  label;
    String  text;
    size_t  maxLength;
    bool    callsign;                   // only A-Z, 0-9 and "-"
    String  enterLabel;
    Screen  backScreen;
    std::function<void(const String&)> done;
};

struct Confirm {
    String  title;
    String  text;
    Screen  backScreen;
    std::function<void()> action;
};

const uint16_t  sleepTimes[]        = {30, 60, 300, 0};         // seconds, 0 = never
const char*     sleepNames[]        = {"30 s", "1 min", "5 min", "Never"};
const uint8_t   gpsIntervals[]      = {10, 30, 60};             // seconds

Preferences     preferences;
bool            vibration           = true;
uint8_t         sleepIndex          = 0;
uint8_t         gpsIntervalIndex    = 1;

bool            asleep              = false;
uint32_t        lastActivity        = 0;
uint32_t        sleepStart          = 0;
bool            usbPresent          = true;
uint32_t        lastUsbCheck        = 0;
uint32_t        nextGpsRead         = 0;
uint32_t        gpsWindowStart      = 0;
bool            gpsWindowOpen       = false;

bool            uiStarted           = false;
bool            needsDraw           = false;            // drawn once at the end of the loop, whatever changed
Screen          screen              = SCREEN_LAUNCHER;
Screen          drawnScreen         = SCREEN_LAUNCHER;
bool            hasBackScreen       = false;            // of the drawn screen: arrow in the banner or backspace key
Screen          backScreen          = SCREEN_LAUNCHER;
std::vector<Button> buttons;
std::vector<std::function<void()>> numberedItems;       // opened also with the keys that have the number printed
std::function<void()> enterAction   = nullptr;          // main button of the screen: enter key
Editor          editor;
Confirm         confirmBox;
int             messagePage         = 0;
int             messageIndex        = 0;
int             stationPage         = 0;
String          selectedStation     = "";
Screen          stationsBackScreen  = SCREEN_APRS_MENU;     // the list opens from two screens
uint8_t         selectedReport      = 0;
int             knownMessages       = 0;
bool            bootButtonHeld      = true;             // it must be released before it is read

String          toastText           = "";
uint32_t        toastTime           = 0;
bool            toastVisible        = false;

String          liveData            = "";               // changing data that is on the display now
uint32_t        lastLiveCheck       = 0;

String          testText            = "";
String          testLastKey         = "---";
int16_t         testX               = -1;
int16_t         testY               = -1;


using namespace EPAPER_Data;

namespace EPAPER_UI {

    void go(Screen newScreen) {
        screen      = newScreen;
        needsDraw   = true;
    }

    // ------------------------------------------------------------ refresh

    uint32_t imageHash() {
        const uint8_t* image    = static_cast<const uint8_t*>(canvas.getBuffer());
        uint32_t hash           = 2166136261u;
        for (size_t i = 0; i < SCREEN_W / 8 * SCREEN_H; i++) hash = (hash ^ image[i]) * 16777619u;
        return hash;
    }

    void present(bool full = false) {
        if (panel == nullptr || canvas.getBuffer() == nullptr) return;
        const uint32_t hash     = imageHash();
        if (hash == shownImage && !full) return;                                        // nothing to change
        shownImage              = hash;
        const uint8_t* image    = static_cast<const uint8_t*>(canvas.getBuffer());      // 1 bit per pixel, 1 = white
        const bool typing       = screen == SCREEN_EDITOR || screen == SCREEN_TEST;     // no flashing between letters
        full                    = full || (partialRefreshes >= FULL_REFRESH_EVERY && !typing);
        if (full) {
            panel->writeImageForFullRefresh(image, 0, 0, SCREEN_W, SCREEN_H);
        } else {
            panel->writeImage(image, 0, 0, SCREEN_W, SCREEN_H);
        }
        panel->refresh(!full);
        panel->powerOff();              // before writing again: that resets the controller, and with the voltages still on the black fades
        panel->writeImageAgain(image, 0, 0, SCREEN_W, SCREEN_H);        // reference for the next partial refresh
        partialRefreshes        = full ? 0 : min(partialRefreshes + 1, 255);
    }

    // ------------------------------------------------------------ drawing helpers

    void text(const String& value, int x, int y, const lgfx::IFont* font, lgfx::textdatum_t datum = lgfx::textdatum_t::middle_left, uint32_t color = BLACK_) {
        canvas.setFont(font);
        canvas.setTextColor(color);
        canvas.setTextDatum(datum);
        canvas.drawString(value.c_str(), x, y);
    }

    int wrappedText(const String& value, int x, int y, int width, int lineHeight, int maxLines, const lgfx::IFont* font) {
        canvas.setFont(font);
        String pending = value;
        int line = 0;
        for (; line < maxLines && pending.length() > 0; line++) {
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
        return y + line * lineHeight;            // next free line
    }

    void centered(const String& value, int y, const lgfx::IFont* font) {
        text(value, SCREEN_W / 2, y, font, lgfx::textdatum_t::middle_center);
    }

    String fitText(const String& value, int width, const lgfx::IFont* font) {
        canvas.setFont(font);
        if (canvas.textWidth(value.c_str()) <= width) return value;
        String fitted = value;
        while (fitted.length() > 0 && canvas.textWidth((fitted + "...").c_str()) > width) fitted.remove(fitted.length() - 1);
        return fitted + "...";
    }

    void addButton(int x, int y, int w, int h, std::function<void()> action) {
        if (x < 2 * MARGIN) {                       // up to the edge of the display: easier to touch
            w += x;
            x = 0;
        }
        if (x + w > SCREEN_W - 2 * MARGIN) w = SCREEN_W - x;
        buttons.push_back({(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, action});
    }

    void button(int x, int y, int w, int h, const String& label, std::function<void()> action, bool filled = false) {
        if (filled) {
            canvas.fillRoundRect(x, y, w, h, 6, BLACK_);
        } else {
            canvas.drawRoundRect(x, y, w, h, 6, BLACK_);
        }
        text(label, x + w / 2, y + h / 2, FONT_BOLD, lgfx::textdatum_t::middle_center, filled ? WHITE_ : BLACK_);
        addButton(x, y, w, h, action);
    }

    int batteryLevel() {                            // -1 = no reading
        const float voltage = BATTERY_Utils::getBatteryInfoVoltage().toFloat();
        if (voltage < 1.5) return -1;
        String percent = BATTERY_Utils::getPercentVoltageBattery(voltage);
        percent.trim();
        return constrain((int)percent.toInt(), 0, 100);
    }

    void drawBattery() {                            // battery shape filled up to its charge, on the black banner
        const int level = batteryLevel();
        if (level < 0) return;
        const int w     = 24;
        const int h     = 13;
        const int x     = SCREEN_W - 6 - w - 2;
        const int y     = 7;
        canvas.drawRoundRect(x, y, w, h, 3, WHITE_);
        canvas.fillRect(x + w, y + 4, 2, h - 8, WHITE_);
        const int charged = (w - 4) * level / 100;
        if (charged > 0) canvas.fillRect(x + 2, y + 2, charged, h - 4, WHITE_);
    }

    void header(const String& title, bool hasBack = false, Screen back = SCREEN_LAUNCHER) {
        canvas.fillRect(0, 0, SCREEN_W, HEADER_H, BLACK_);
        int x           = MARGIN;
        hasBackScreen   = hasBack;
        backScreen      = back;
        if (hasBack) {
            canvas.fillTriangle(MARGIN, HEADER_H / 2, MARGIN + 10, HEADER_H / 2 - 8, MARGIN + 10, HEADER_H / 2 + 8, WHITE_);
            addButton(0, 0, 80, HEADER_H + 8, [back]() { go(back); });
            x = 28;
        }
        text(fitText(title, SCREEN_W - 40 - x, FONT_BOLD), x, HEADER_H / 2, FONT_BOLD, lgfx::textdatum_t::middle_left, WHITE_);
        drawBattery();
    }

    void list(const std::vector<Item>& items, bool numbered = false) {
        int y = HEADER_H + 2;
        for (size_t i = 0; i < items.size() && i < ROWS_PER_PAGE; i++) {
            const Item& item    = items[i];
            const String label  = (numbered ? String(i + 1) + ". " : String("")) + item.label;
            text(label, MARGIN, y + ROW_H / 2, FONT_BOLD);
            canvas.setFont(FONT_BOLD);
            const int space     = SCREEN_W - 2 * MARGIN - 8 - canvas.textWidth(label.c_str());
            if (item.value != "") text(fitText(item.value, space, FONT_TEXT), SCREEN_W - MARGIN, y + ROW_H / 2, FONT_TEXT, lgfx::textdatum_t::middle_right);
            canvas.drawFastHLine(MARGIN, y + ROW_H - 1, SCREEN_W - 2 * MARGIN, BLACK_);
            if (item.action != nullptr) addButton(0, y, SCREEN_W, ROW_H, item.action);
            if (numbered) numberedItems.push_back(item.action);
            y += ROW_H;
        }
    }

    void infoRow(int y, const String& label, const String& value) {
        text(label, MARGIN, y, FONT_BOLD);
        canvas.setFont(FONT_BOLD);
        const int space = SCREEN_W - 2 * MARGIN - 8 - canvas.textWidth(label.c_str());
        text(fitText(value, space, FONT_TEXT), SCREEN_W - MARGIN, y, FONT_TEXT, lgfx::textdatum_t::middle_right);
    }

    void pager(int* page, int pages) {
        if (pages < 2) return;
        if (*page > 0) button(MARGIN, 287, 76, 29, "Newer", [page]() { (*page)--; needsDraw = true; });
        text(String(*page + 1) + " / " + String(pages), SCREEN_W / 2, 302, FONT_TEXT, lgfx::textdatum_t::middle_center);
        if (*page < pages - 1) button(SCREEN_W - MARGIN - 76, 287, 76, 29, "Older", [page]() { (*page)++; needsDraw = true; });
    }

    void drawBitmap(const uint8_t* bitmap, int x, int y, int scale) {
        for (int line = 0; line < 14; line++) {
            for (int column = 0; column < 16; column++) {
                if (bitmap[line * 2 + column / 8] & (0x80 >> (column % 8))) canvas.fillRect(x + column * scale, y + line * scale, scale, scale, BLACK_);
            }
        }
    }

    void drawSymbol(int x, int y, int scale) {
        for (int i = 0; i < symbolArraySize; i++) {
            if (currentBeacon->symbol != symbolArray[i]) continue;
            drawBitmap(symbolsAPRS[i], x, y, scale);
            return;
        }
        text(currentBeacon->symbol, x + 8 * scale, y + 7 * scale, FONT_HUGE, lgfx::textdatum_t::middle_center);
    }

    // ------------------------------------------------------------ notices

    void drawToast() {
        const int y = HEADER_H + 6;
        const int h = 94;
        canvas.fillRect(MARGIN - 4, y, SCREEN_W - 2 * MARGIN + 8, h, WHITE_);
        for (int i = 0; i < 3; i++) canvas.drawRect(MARGIN - 4 + i, y + i, SCREEN_W - 2 * MARGIN + 8 - 2 * i, h - 2 * i, BLACK_);
        wrappedText(toastText, MARGIN + 6, y + 17, SCREEN_W - 2 * MARGIN - 12, 20, 4, FONT_BOLD);
    }

    void toast(const String& value) {               // it does not stop the tracker
        if (asleep || value == "") return;
        toastText       = value;
        toastTime       = millis();
        toastVisible    = true;
        needsDraw       = true;
    }

    void bootMessage(const String& title, const String* const lines[], int count) {
        canvas.fillScreen(WHITE_);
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
        present(true);
    }

    void webConfigScreen(const String& network, const String& password, const String& address) {
        canvas.fillScreen(WHITE_);
        header("Setup from your phone");
        text("1. Join this WiFi:", MARGIN, 54, &fonts::FreeSansBold9pt7b);
        text(network, 28, 82, &fonts::FreeSansBold12pt7b);
        text("Password:", 28, 112, &fonts::FreeSans9pt7b);
        text(password == "1234567890" ? password : String("(your own)"), 28, 138, &fonts::FreeSansBold12pt7b);     // only the default one is shown
        text("2. Open in the browser:", MARGIN, 186, &fonts::FreeSansBold9pt7b);
        text(address, 28, 214, &fonts::FreeSansBold12pt7b);
        text("3. Set your callsign", MARGIN, 262, &fonts::FreeSansBold9pt7b);
        text("and save", 28, 284, &fonts::FreeSansBold9pt7b);
        present(true);
    }

    // ------------------------------------------------------------ screens

    bool callsignMissing() {
        return APRSPacketLib::checkNocall(currentBeacon->callsign);
    }

    bool callsignReady() {                          // warns if there is no callsign to transmit
        if (!callsignMissing()) return true;
        toast("Set your callsign first: Board Settings > Web configuration");
        return false;
    }

    void askConfirm(const String& title, const String& value, std::function<void()> action) {
        confirmBox = {title, value, screen, action};
        go(SCREEN_CONFIRM);
    }

    void drawConfirm() {
        header(confirmBox.title, true, confirmBox.backScreen);
        wrappedText(confirmBox.text, MARGIN, 80, SCREEN_W - 2 * MARGIN, 24, 6, FONT_TEXT);
        enterAction = []() {
            auto action = confirmBox.action;        // the action may open another screen
            action();
        };
        button(MARGIN, 250, 104, 44, "Cancel", []() { go(confirmBox.backScreen); });
        button(SCREEN_W - MARGIN - 104, 250, 104, 44, "Confirm", enterAction, true);
    }

    void restart(const String& reason) {
        const String line = "Restarting...";
        const String* const lines[] = {&line};
        bootMessage(reason, lines, 1);
        ESP.restart();
    }

    void tile(int column, int line, const String& title, const String& subtitle, const String& extra, Screen target) {
        const int w     = 108;
        const int h     = 80;
        const int x     = MARGIN + column * (w + 8);
        const int y     = 132 + line * (h + 8);
        for (int i = 0; i < 2; i++) canvas.drawRoundRect(x + i, y + i, w - 2 * i, h - 2 * i, 10 - i, BLACK_);
        text(title, x + w / 2, y + 21, FONT_TEXT, lgfx::textdatum_t::middle_center);
        text(subtitle, x + w / 2, y + 41, FONT_TEXT, lgfx::textdatum_t::middle_center);
        text(extra, x + w / 2, y + 63, FONT_TEXT, lgfx::textdatum_t::middle_center);
        addButton(x, y, w, h, [target]() { go(target); });
    }

    void drawDateTime(int y, const lgfx::IFont* font) {     // date on the left, UTC time from the middle of the screen
        const time_t timeNow = now();
        text(Utils::createDateString(timeNow), MARGIN, y, font);
        text(Utils::createTimeString(timeNow).substring(0, 5) + " (UTC)", SCREEN_W / 2 + 12, y, font);
    }

    void drawLauncher() {
        header("LoRa APRS Tracker");
        drawDateTime(44, FONT_TEXT);
        if (callsignMissing()) {
            centered("NO CALLSIGN", 76, FONT_BIG);
        } else {
            centered(currentBeacon->callsign, 76, FONT_HUGE);
        }
        button(MARGIN, 100, SCREEN_W - 2 * MARGIN, 26, "Board Settings", []() { go(SCREEN_SETTINGS); });
        const int messages = MSG_Utils::getNumAPRSMessages();
        tile(0, 0, "LoRa APRS", "Tracker", messages == 0 ? String("") : String(messages) + (messages == 1 ? " message" : " messages"), SCREEN_APRS);
        tile(1, 0, "App 2", "soon", "", SCREEN_APP2);
        tile(0, 1, "App 3", "soon", "", SCREEN_APP3);
        tile(1, 1, "App 4", "soon", "", SCREEN_APP4);
        centered("v" + versionNumber + "  " + versionDate, 310, FONT_TEXT);
    }

    void drawPlaceholder(const String& title) {
        header(title, true);
        centered("Coming soon", 150, FONT_BIG);
        centered("APRS keeps running", 185, FONT_TEXT);
    }

    void openWebConfig() {
        askConfirm("Web configuration", "Restart with WiFi on, to configure the tracker from your phone?", []() {
            Config.wifiAP.active = true;
            if (Config.writeFile()) {
                restart("Web configuration");
            } else {
                Config.wifiAP.active = false;
                go(confirmBox.backScreen);
                toast("Configuration could not be saved");
            }
        });
    }

    void drawSettings() {
        header("Board Settings", true);
        list({
            {"GPS", Config.disableGPS ? "Off" : "On", []() {
                askConfirm("GPS", Config.disableGPS ? "Turn GPS on and restart?" : "Turn GPS off and restart?", []() {
                    Config.disableGPS = !Config.disableGPS;
                    Config.writeFile();
                    restart("GPS changed");
                });
            }},
            {"GPS check asleep", String(gpsIntervals[gpsIntervalIndex]) + " s", []() {
                gpsIntervalIndex = (gpsIntervalIndex + 1) % sizeof(gpsIntervals);
                preferences.putUChar("gpsInterval", gpsIntervalIndex);
                needsDraw = true;
            }},
            {"Sleep after", sleepNames[sleepIndex], []() {
                sleepIndex = (sleepIndex + 1) % (sizeof(sleepTimes) / sizeof(sleepTimes[0]));
                preferences.putUChar("sleep", sleepIndex);
                needsDraw = true;
            }},
            {"Vibrate on message", vibration ? "On" : "Off", []() {
                vibration = !vibration;
                preferences.putBool("vibration", vibration);
                if (vibration) TDeckPro_Board::vibrate();
                needsDraw = true;
            }},
            {"Battery", BATTERY_Utils::getBatteryInfoVoltage() + " V  " + String(BQ_Power::batteryCurrent()) + " mA", nullptr},
            {"Test keyboard, touch", "", []() { go(SCREEN_TEST); }},
            {"Web configuration", "", openWebConfig}
        });
        button(MARGIN, 286, 108, 30, "Restart", []() {
            askConfirm("Restart", "Restart the tracker?", []() { restart("See you soon"); });
        });
        button(SCREEN_W - MARGIN - 108, 286, 108, 30, "Power off", []() {
            askConfirm("Power off", "LoRa and GPS stop too. Press BOOT to start again.", []() { POWER_Utils::shutdown(); });
        }, true);
    }

    void sendBeacon() {
        if (!callsignReady()) return;
        if (disableGPS) {
            toast("GPS is off: no position to send");
            return;
        }
        sendUpdate = true;
        toast(gps.location.isValid() ? "Sending beacon" : "Beacon goes out when GPS has a position");
    }

    void openStations(Screen back) {
        stationsBackScreen  = back;
        stationPage         = 0;
        go(SCREEN_STATIONS);
    }

    void drawAprs() {
        header("LoRa APRS Tracker", true);
        text(callsignMissing() ? String("NO CALLSIGN") : currentBeacon->callsign, MARGIN, 50, callsignMissing() ? FONT_BIG : FONT_HUGE);
        drawSymbol(SCREEN_W - MARGIN - 32, 36, 2);
        drawDateTime(76, FONT_TEXT);
        canvas.drawFastHLine(MARGIN, 87, SCREEN_W - 2 * MARGIN, BLACK_);

        if (disableGPS) {
            text("GPS off", MARGIN, 104, FONT_BOLD);
        } else if (!gps.location.isValid()) {
            text("Waiting for GPS...", MARGIN, 104, FONT_BOLD);
            text("Satellites: " + String(gps.satellites.value()), MARGIN, 128, FONT_TEXT);
        } else {
            const double latitude   = gps.location.lat();
            const double longitude  = gps.location.lng();
            text(String(latitude, 4), MARGIN, 101, FONT_BIG);
            text(String(longitude, 4), SCREEN_W - MARGIN, 101, FONT_BIG, lgfx::textdatum_t::middle_right);
            text(String(Utils::getMaidenheadLocator(latitude, longitude, 8)), MARGIN, 122, FONT_TEXT);
            text(String(gps.satellites.value()) + " satellites", SCREEN_W / 2 + 12, 122, FONT_TEXT);
            const String values[]   = {String(gps.speed.kmph(), 0), String(gps.altitude.meters(), 0), gps.speed.kmph() < 1 ? String("---") : String(gps.course.deg(), 0)};
            const char* names[]     = {"km/h", "m alt", "course"};
            for (int i = 0; i < 3; i++) {
                const int center = 42 + i * 78;
                text(values[i], center, 145, FONT_BIG, lgfx::textdatum_t::middle_center);
                text(names[i], center, 164, FONT_TEXT, lgfx::textdatum_t::middle_center);
            }
        }
        canvas.drawFastHLine(MARGIN, 176, SCREEN_W - 2 * MARGIN, BLACK_);
        const char* names[]     = {"LoRa", "Last Rx", "Last Tx"};
        const String values[]   = {
            "F" + String(loraIndex + 1) + "  " + String(currentLoRaType->frequency / 1000000.0, 3),
            MSG_Utils::getLastHeardTracker(),
            lastTxTime == 0 ? String("---") : String((millis() - lastTxTime) / 60000) + " min ago"
        };
        for (int i = 0; i < 3; i++) {
            text(names[i], MARGIN, 190 + i * 20, FONT_BOLD);
            text(values[i], 88, 190 + i * 20, FONT_TEXT);
        }
        button(MARGIN, 245, 108, 32, "Beacon", sendBeacon, true);
        button(SCREEN_W - MARGIN - 108, 245, 108, 32, "Msgs: " + String(MSG_Utils::getNumAPRSMessages()), []() { go(SCREEN_MESSAGES); });
        button(MARGIN, 283, 108, 32, "Menu", []() { go(SCREEN_APRS_MENU); });
        button(SCREEN_W - MARGIN - 108, 283, 108, 32, "Heard", []() { openStations(SCREEN_APRS); });
    }

    void drawAprsMenu() {
        header("APRS menu", true, SCREEN_APRS);
        auto soon = []() { toast("Coming in the next stage"); };
        list({
            {"Messages",        String(MSG_Utils::getNumAPRSMessages()), []() { go(SCREEN_MESSAGES); }},
            {"Configuration",   "", []() { go(SCREEN_CONFIG); }},
            {"Reports",         "", []() { go(SCREEN_REPORTS); }},
            {"Heard Stations",  heardStations.empty() ? String("") : String(heardStations.size()), []() { openStations(SCREEN_APRS_MENU); }},
            {"Winlink / Mail",  "soon", soon},
            {"Extras",          "soon", soon}
        }, true);
    }

    void drawConfig() {
        header("Configuration", true, SCREEN_APRS_MENU);
        list({
            {"My station",      callsignMissing() ? String("NOT SET") : currentBeacon->callsign, nullptr},
            {"LoRa",            String(currentLoRaType->frequency / 1000000.0, 3) + " MHz", nullptr},
            {"Web configuration", "", openWebConfig}
        });
        wrappedText("Changing them on this screen comes in the next stages.", MARGIN, 165, SCREEN_W - 2 * MARGIN, 18, 3, FONT_TEXT);
    }

    // ------------------------------------------------------------ messages

    void openEditor(const Editor& newEditor) {
        editor = newEditor;
        go(SCREEN_EDITOR);
    }

    void openMessages() {
        if (MSG_Utils::getNumAPRSMessages() == 0) {
            toast("No messages saved");
            return;
        }
        MSG_Utils::loadMessagesFromMemory(0);
        messagePage = 0;
        go(SCREEN_MESSAGE_LIST);
    }

    void sendMessageTo(const String& station, Screen back) {
        openEditor({"To " + station, "Message", "", APRS_MSG_MAX, false, "Send", back, [station](const String& value) {
            MSG_Utils::addToOutputBuffer(0, station, value);
            go(SCREEN_MESSAGES);
            toast("Sending to " + station);
        }});
    }

    void writeMessage() {
        if (!callsignReady()) return;
        openEditor({"Write message", "To (callsign)", "", 9, true, "Next", SCREEN_MESSAGES, [](const String& value) {
            sendMessageTo(value, SCREEN_MESSAGES);
        }});
    }

    void deleteMessages() {
        if (MSG_Utils::getNumAPRSMessages() == 0) {
            toast("No messages saved");
            return;
        }
        askConfirm("Delete", "Delete all the APRS messages?", []() {
            MSG_Utils::deleteFile(0);
            MSG_Utils::clearAPRSMessages();
            knownMessages = 0;
            go(SCREEN_MESSAGES);
        });
    }

    void drawMessages() {
        header("Messages", true, SCREEN_APRS);
        list({
            {"Read",            String(MSG_Utils::getNumAPRSMessages()), openMessages},
            {"Write",           "", writeMessage},
            {"Delete all",      "", deleteMessages},
            {"APRSThursday",    "", []() { go(SCREEN_THURSDAY); }}
        });
    }

    void drawMessageList() {
        header("Messages", true, SCREEN_MESSAGES);
        const int total = loadedAPRSMessages.size();
        const int pages = max(1, (total + MESSAGES_PER_PAGE - 1) / MESSAGES_PER_PAGE);
        messagePage     = constrain(messagePage, 0, pages - 1);
        for (int i = 0; i < MESSAGES_PER_PAGE; i++) {
            const int index = total - 1 - (messagePage * MESSAGES_PER_PAGE + i);        // newest first
            if (index < 0) break;
            const String& message   = loadedAPRSMessages[index];
            const int comma         = message.indexOf(",");
            const int y             = HEADER_H + 2 + i * MESSAGE_ROW_H;
            String preview          = message.substring(comma + 1);
            preview.trim();
            text(message.substring(0, comma), MARGIN, y + 11, FONT_BOLD);
            text(fitText(preview, SCREEN_W - 2 * MARGIN, FONT_TEXT), MARGIN, y + 31, FONT_TEXT);
            canvas.drawFastHLine(MARGIN, y + MESSAGE_ROW_H - 1, SCREEN_W - 2 * MARGIN, BLACK_);
            addButton(0, y, SCREEN_W, MESSAGE_ROW_H, [index]() {
                messageIndex = index;
                go(SCREEN_MESSAGE);
            });
        }
        pager(&messagePage, pages);
    }

    void drawMessage() {
        header("Message", true, SCREEN_MESSAGE_LIST);
        if (messageIndex < 0 || messageIndex >= (int)loadedAPRSMessages.size()) return;
        const String& message   = loadedAPRSMessages[messageIndex];
        const int comma         = message.indexOf(",");
        const String sender     = message.substring(0, comma);
        String body             = message.substring(comma + 1);
        body.trim();
        text("From", MARGIN, 50, FONT_TEXT);
        text(sender, 56, 50, FONT_BIG);
        canvas.drawFastHLine(MARGIN, 68, SCREEN_W - 2 * MARGIN, BLACK_);
        wrappedText(body, MARGIN, 86, SCREEN_W - 2 * MARGIN, 22, 8, FONT_TEXT);
        enterAction = [sender]() {
            if (callsignReady()) sendMessageTo(sender, SCREEN_MESSAGE);
        };
        button(MARGIN, 276, SCREEN_W - 2 * MARGIN, 38, "Reply", enterAction, true);
    }

    void thursdayMessage(const String& title, const String& station, const String& prefix) {
        if (!callsignReady()) return;
        openEditor({title, "Message", "Happy #APRSThursday from LoRa Tracker 73!", APRS_MSG_MAX - prefix.length(), false, "Send", SCREEN_THURSDAY, [station, prefix](const String& value) {
            MSG_Utils::addToOutputBuffer(0, station, prefix + value);
            go(SCREEN_THURSDAY);
            toast("Sending to " + station);
        }});
    }

    void thursdayCommand(const String& command, const String& notice) {
        if (!callsignReady()) return;
        MSG_Utils::addToOutputBuffer(0, "ANSRVR", command);
        toast(notice);
    }

    void drawThursday() {
        header("APRSThursday", true, SCREEN_MESSAGES);
        list({
            {"Check in",        "", []() { thursdayMessage("Check in", "APRSPH", "HOTG "); }},
            {"Join",            "", []() { thursdayMessage("Join", "ANSRVR", "CQ HOTG "); }},
            {"Unsubscribe",     "", []() { thursdayCommand("U HOTG", "Unsubscribing from APRSThursday"); }},
            {"Keep subscribed", "+12 h", []() { thursdayCommand("K HOTG", "Subscribed for 12 more hours"); }}
        });
    }

    // ------------------------------------------------------------ heard stations

    void drawStations() {
        header("Heard Stations", true, stationsBackScreen);
        if (heardStations.empty()) {
            centered("No stations heard yet", 160, FONT_BOLD);
            return;
        }
        const int pages = (heardStations.size() + MESSAGES_PER_PAGE - 1) / MESSAGES_PER_PAGE;
        stationPage     = constrain(stationPage, 0, pages - 1);
        for (int i = 0; i < MESSAGES_PER_PAGE; i++) {
            const size_t index = stationPage * MESSAGES_PER_PAGE + i;
            if (index >= heardStations.size()) break;
            const HeardStation& station = heardStations[index];
            const int y = HEADER_H + 2 + i * MESSAGE_ROW_H;
            text(station.packet.sender, MARGIN, y + 11, FONT_BOLD);
            text(heardAgo(station), SCREEN_W - MARGIN, y + 11, FONT_TEXT, lgfx::textdatum_t::middle_right);
            text(distanceTo(station), MARGIN, y + 31, FONT_TEXT);
            text(courseTo(station), SCREEN_W / 2, y + 31, FONT_TEXT);
            canvas.drawFastHLine(MARGIN, y + MESSAGE_ROW_H - 1, SCREEN_W - 2 * MARGIN, BLACK_);
            const String callsign = station.packet.sender;      // the order changes with each packet
            addButton(0, y, SCREEN_W, MESSAGE_ROW_H, [callsign]() {
                selectedStation = callsign;
                go(SCREEN_STATION);
            });
        }
        pager(&stationPage, pages);
    }

    void drawStationSymbol(int y, const HeardStation& station) {
        int index = -1;                             // the drawings are only of the primary table ("/")
        if (station.overlay == "/") {
            for (int i = 0; i < symbolArraySize; i++) if (station.symbol == symbolArray[i]) index = i;
        }
        infoRow(y, "Symbol", index != -1 ? String("") : station.symbol == "" ? String("---") : station.overlay + station.symbol);
        if (index == -1) return;                    // no drawing: table (or overlay) + symbol, as in the packet
        drawBitmap(symbolsAPRS[index], SCREEN_W - MARGIN - 16, y - 7, 1);
        text(station.overlay + station.symbol, SCREEN_W - MARGIN - 24, y, FONT_TEXT, lgfx::textdatum_t::middle_right);
    }

    void drawStation() {
        header(selectedStation, true, SCREEN_STATIONS);
        const HeardStation* found = nullptr;
        for (const HeardStation& station : heardStations) if (station.packet.sender == selectedStation) found = &station;
        if (found == nullptr) {
            centered("No longer in the last " + String(HEARD_STATIONS_MAX), 160, FONT_BOLD);
            return;
        }
        const HeardStation& station = *found;
        const String ago = heardAgo(station);
        int y = HEADER_H + 14;
        infoRow(y, "Heard", ago == "now" ? ago : ago + " ago");
        drawStationSymbol(y += INFO_ROW_H, station);
        infoRow(y += INFO_ROW_H, "Distance", distanceTo(station));
        infoRow(y += INFO_ROW_H, "Course to it", courseTo(station));
        infoRow(y += INFO_ROW_H, "Pos", station.hasPosition ? String(station.latitude, 4) + "  " + String(station.longitude, 4) : String("---"));
        infoRow(y += INFO_ROW_H, "Moving", station.speed > 0 ? String(station.speed) + " km/h  " + String(station.course) + " " + TinyGPSPlus::cardinal(station.course) : String("---"));
        infoRow(y += INFO_ROW_H, "Altitude", station.altitude != 0 ? String(station.altitude) + " m" : String("---"));
        infoRow(y += INFO_ROW_H, "Signal", String(station.packet.rssi) + " dBm  " + String(station.packet.snr, 1) + " dB");
        infoRow(y += INFO_ROW_H, "Path", station.packet.path == "" ? String("Direct") : station.packet.path);
        infoRow(y += INFO_ROW_H, "Last", packetType(station.packet));
        canvas.drawFastHLine(MARGIN, y + 11, SCREEN_W - 2 * MARGIN, BLACK_);
        y += 23;                                    // two lines: comment, status or one of each
        const bool both = station.comment != "" && station.status != "";
        if (station.comment != "") y = wrappedText(station.comment, MARGIN, y, SCREEN_W - 2 * MARGIN, 18, both ? 1 : 2, FONT_TEXT);
        if (station.status != "") wrappedText(station.status, MARGIN, y, SCREEN_W - 2 * MARGIN, 18, both ? 1 : 2, FONT_TEXT);
        const String callsign = selectedStation;
        enterAction = [callsign]() {
            if (callsignReady()) sendMessageTo(callsign, SCREEN_STATION);
        };
        button(MARGIN, 285, SCREEN_W - 2 * MARGIN, 31, "Send message", enterAction, true);
    }

    // ------------------------------------------------------------ reports

    const char* const reportNames[REPORT_COUNT] = {"Weather", "Hospital", "Police", "Fire station"};

    void requestSelectedReport() {
        if (!callsignReady()) return;
        const String problem = requestReport(selectedReport);
        if (problem != "") toast(problem);
        needsDraw = true;
    }

    void drawReports() {
        header("Reports", true, SCREEN_APRS_MENU);
        std::vector<Item> items;
        for (int i = 0; i < REPORT_COUNT; i++) {
            items.push_back({reportNames[i], reportState(reports[i]), [i]() {
                selectedReport = i;
                go(SCREEN_REPORT);
            }});
        }
        list(items);
        wrappedText("Answers come back only if an iGate near you also transmits to LoRa. They are saved in Messages too.", MARGIN, 195, SCREEN_W - 2 * MARGIN, 20, 5, FONT_TEXT);
    }

    void drawReport() {
        const Report& report = reports[selectedReport];
        header(report.name, true, SCREEN_REPORTS);
        infoRow(46, "Asked to", report.service);
        infoRow(68, "State", report.waiting || !report.lines.empty() ? reportState(report) : String("Not requested yet"));
        canvas.drawFastHLine(MARGIN, 82, SCREEN_W - 2 * MARGIN, BLACK_);
        int y = 97;
        if (report.waiting && !report.lines.empty()) {
            text("Previous answer, " + elapsed(report.answerTime), MARGIN, y, FONT_BOLD);
            y += 20;
        }
        const int lineH = 19;
        for (const String& line : report.lines) {   // very long answers are complete in Messages
            const int freeLines = (240 - y) / lineH;
            if (freeLines < 1) break;
            y = wrappedText(line, MARGIN, y, SCREEN_W - 2 * MARGIN, lineH, freeLines, FONT_TEXT) + 3;
        }
        centered("Uses your last beacon", 248, FONT_TEXT);
        centered("heard by an iGate", 265, FONT_TEXT);
        enterAction = requestSelectedReport;
        button(MARGIN, 281, SCREEN_W - 2 * MARGIN, 35, "Request", enterAction, true);
    }

    // ------------------------------------------------------------ editor

    void editorDone() {
        String value = editor.text;
        value.trim();
        if (value.length() == 0) return;
        auto done = editor.done;                    // it may open another editor
        done(value);
    }

    void editorKey(char key) {
        if (key == KEY_ENTER) {
            editorDone();
            return;
        }
        if (key == KEY_BACKSPACE) {
            if (editor.text.length() > 0) editor.text.remove(editor.text.length() - 1);
        } else if (editor.text.length() < editor.maxLength) {
            if (editor.callsign) {
                key = toupper(key);
                if (!isalnum(key) && key != '-') return;
            }
            editor.text += key;
        }
        needsDraw = true;
    }

    void drawEditor() {
        header(editor.title, true, editor.backScreen);
        text(editor.label, MARGIN, 46, FONT_TEXT);
        text(String(editor.text.length()) + " / " + String(editor.maxLength), SCREEN_W - MARGIN, 46, FONT_TEXT, lgfx::textdatum_t::middle_right);
        const int h = editor.callsign ? 48 : 148;
        canvas.drawRect(MARGIN, 60, SCREEN_W - 2 * MARGIN, h, BLACK_);
        canvas.drawRect(MARGIN + 1, 61, SCREEN_W - 2 * MARGIN - 2, h - 2, BLACK_);
        if (editor.callsign) {
            text(editor.text + "_", MARGIN + 8, 84, FONT_BIG);
            centered("Numbers and dash: sym", 128, FONT_TEXT);
        } else {
            wrappedText(editor.text + "_", MARGIN + 8, 78, SCREEN_W - 2 * MARGIN - 16, 23, 6, FONT_TEXT);
        }
        button(SCREEN_W - MARGIN - 128, 276, 128, 38, editor.enterLabel, editorDone, true);
        text("or enter", MARGIN, 295, FONT_TEXT);
    }

    // ------------------------------------------------------------ keyboard and touch test

    // corners and center of the display, to check that the touch matches the image
    const int16_t testBoxes[][2] = {{0, HEADER_H}, {SCREEN_W - TEST_BOX, HEADER_H}, {(SCREEN_W - TEST_BOX) / 2, 160}, {0, SCREEN_H - TEST_BOX}, {SCREEN_W - TEST_BOX, SCREEN_H - TEST_BOX}};

    void drawTest() {
        header("Keyboard test", true, SCREEN_SETTINGS);
        for (int i = 0; i < 5; i++) {
            const int16_t x = testBoxes[i][0], y = testBoxes[i][1];
            const bool touched = testX >= x && testX < x + TEST_BOX && testY >= y && testY < y + TEST_BOX;
            if (touched) {
                canvas.fillRect(x, y, TEST_BOX, TEST_BOX, BLACK_);
            } else {
                canvas.drawRect(x, y, TEST_BOX, TEST_BOX, BLACK_);
            }
            text(String(i + 1), x + TEST_BOX / 2, y + TEST_BOX / 2, &fonts::FreeSansBold9pt7b, lgfx::textdatum_t::middle_center, touched ? WHITE_ : BLACK_);
        }
        centered("Key: " + testLastKey, 43, &fonts::FreeSansBold9pt7b);
        wrappedText(testText + "_", MARGIN, 78, SCREEN_W - 2 * MARGIN, 22, 4, &fonts::FreeSans9pt7b);
        centered(testX < 0 ? String("Touch the numbers") : "Touch: " + String(testX) + ", " + String(testY), 212, &fonts::FreeSansBold9pt7b);
        centered("Shift or sym: tap or hold", 236, FONT_TEXT);
        centered("Alt + B: keyboard light", 254, FONT_TEXT);
        centered("Arrow or BOOT: exit", 272, FONT_TEXT);
        centered(String(TDeckPro_Board::isV11() ? "V1.1  " : "V1.0  ") + TDeckPro_Input::touchChip(), 305, FONT_TEXT);
        if (testX >= 0) {
            canvas.drawFastHLine(testX - 8, testY, 17, BLACK_);
            canvas.drawFastVLine(testX, testY - 8, 17, BLACK_);
        }
    }

    void testKey(char key) {
        if (key == KEY_BACKSPACE) {
            testLastKey = "backspace";
            if (testText.length() > 0) testText.remove(testText.length() - 1);
        } else if (key == KEY_ENTER) {
            testLastKey = "enter";
            testText    = "";
        } else {
            testLastKey = key == ' ' ? String("space") : String(key);
            if (testText.length() < APRS_MSG_MAX) testText += key;
        }
        needsDraw = true;
    }

    // ------------------------------------------------------------ navigation

    String getLiveData() {
        if (screen == SCREEN_STATIONS || screen == SCREEN_STATION) {
            String ages = String(heardCounter);
            for (const HeardStation& station : heardStations) ages += "," + heardAgo(station);
            return ages;
        }
        if (screen == SCREEN_REPORTS || screen == SCREEN_REPORT) {
            String states = String(reportCounter);
            for (const Report& report : reports) states += "," + reportState(report);
            return states;
        }
        if (screen != SCREEN_LAUNCHER && screen != SCREEN_APRS) return "";
        String data = Utils::createTimeString(now()).substring(0, 5) + String(batteryLevel()) + currentBeacon->callsign + String(MSG_Utils::getNumAPRSMessages());
        if (screen == SCREEN_APRS) {
            data += MSG_Utils::getLastHeardTracker() + "," + String((millis() - lastTxTime) / 60000) + "," + String(lastTxTime != 0) + String(gps.satellites.value());
            if (gps.location.isValid()) {
                data += "," + String(gps.location.lat(), 4) + String(gps.location.lng(), 4);
                data += String(gps.speed.kmph(), 0) + "," + String(gps.altitude.meters() / 10, 0);
            }
        }
        return data;
    }

    void drawScreen() {
        needsDraw       = false;
        buttons.clear();
        numberedItems.clear();
        enterAction     = nullptr;
        const bool screenChanged = screen != drawnScreen;
        drawnScreen     = screen;
        liveData        = getLiveData();
        lastLiveCheck   = millis();
        canvas.fillScreen(WHITE_);
        switch (screen) {
            case SCREEN_LAUNCHER:       drawLauncher(); break;
            case SCREEN_SETTINGS:       drawSettings(); break;
            case SCREEN_TEST:           drawTest(); break;
            case SCREEN_APP2:           drawPlaceholder("App 2"); break;
            case SCREEN_APP3:           drawPlaceholder("App 3"); break;
            case SCREEN_APP4:           drawPlaceholder("App 4"); break;
            case SCREEN_APRS:           drawAprs(); break;
            case SCREEN_APRS_MENU:      drawAprsMenu(); break;
            case SCREEN_CONFIG:         drawConfig(); break;
            case SCREEN_MESSAGES:       drawMessages(); break;
            case SCREEN_MESSAGE_LIST:   drawMessageList(); break;
            case SCREEN_MESSAGE:        drawMessage(); break;
            case SCREEN_THURSDAY:       drawThursday(); break;
            case SCREEN_EDITOR:         drawEditor(); break;
            case SCREEN_CONFIRM:        drawConfirm(); break;
            case SCREEN_STATIONS:       drawStations(); break;
            case SCREEN_STATION:        drawStation(); break;
            case SCREEN_REPORTS:        drawReports(); break;
            case SCREEN_REPORT:         drawReport(); break;
        }
        if (toastVisible) drawToast();
        present();
        if (screenChanged) TDeckPro_Input::discard(screen != SCREEN_EDITOR);    // they were for the previous screen. Keys typed for an editor are kept
    }

    void press(int x, int y) {
        for (size_t i = 0; i < buttons.size(); i++) {
            const Button& b = buttons[i];
            if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) {
                auto action = b.action;             // the action may clear this list
                action();
                return;
            }
        }
    }

    void pressKey(char key) {
        if (screen == SCREEN_EDITOR) {
            editorKey(key);
        } else if (screen == SCREEN_TEST) {
            testKey(key);
        } else if (key == KEY_BACKSPACE) {
            if (hasBackScreen) go(backScreen);
        } else if (key == KEY_ENTER) {
            auto action = enterAction;
            if (action != nullptr) action();
        } else if (numberedItems.size() > 0) {      // the keys with 1-9 printed, with or without sym
            const char* const letters = "wersdfzxc";
            const char* found   = strchr(letters, tolower(key));
            const int number    = isdigit(key) ? key - '0' : found != nullptr ? found - letters + 1 : 0;
            if (number < 1 || number > (int)numberedItems.size()) return;
            auto action = numberedItems[number - 1];
            if (action != nullptr) action();
        }
    }

    void readInputs() {
        TDeckPro_Input::poll();
        char key;
        int16_t x, y;
        const Screen before = screen;
        while (screen == before && TDeckPro_Input::readKey(key)) pressKey(key);     // a new screen is drawn before more keys
        if (screen != before) return;
        if (TDeckPro_Input::readTap(x, y)) {
            if (screen == SCREEN_TEST) {
                testX       = x;
                testY       = y;
                needsDraw   = true;
                logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "Touch", "x=%d y=%d", x, y);
            }
            press(x, y);
        }
    }

    // ------------------------------------------------------------ sleep

    void drawSleepScreen() {
        const int messages = MSG_Utils::getNumAPRSMessages();
        if (messages > 0) MSG_Utils::loadMessagesFromMemory(0);
        canvas.fillScreen(WHITE_);
        centered("LoRa APRS", 34, FONT_HUGE);
        centered("Tracker", 68, FONT_HUGE);
        canvas.drawFastHLine(60, 92, SCREEN_W - 120, BLACK_);
        if (callsignMissing()) {
            centered("NO CALLSIGN", 120, FONT_BIG);
        } else {
            centered(currentBeacon->callsign, 120, FONT_HUGE);
        }
        centered("Sleeping, LoRa listening", 150, FONT_TEXT);
        if (messages > 0 && loadedAPRSMessages.size() > 0) {
            const String& message   = loadedAPRSMessages.back();
            const int comma         = message.indexOf(",");
            String body             = message.substring(comma + 1);
            body.trim();
            canvas.drawFastHLine(MARGIN, 168, SCREEN_W - 2 * MARGIN, BLACK_);
            text(message.substring(0, comma), MARGIN, 184, FONT_BOLD);
            text(String(messages) + " saved", SCREEN_W - MARGIN, 184, FONT_TEXT, lgfx::textdatum_t::middle_right);
            wrappedText(body, MARGIN, 208, SCREEN_W - 2 * MARGIN, 20, 4, FONT_TEXT);
        }
        centered("Press any key or touch", 306, FONT_TEXT);
        present(true);
    }

    void goToSleep() {
        logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "TDeckPro", "Screen sleeping");
        asleep          = true;
        toastVisible    = false;
        TDeckPro_Input::allowLight(false);
        drawSleepScreen();
        TDeckPro_Input::discard(true);
        sleepStart      = millis();
        setCpuFrequencyMhz(80);
        nextGpsRead     = millis() + gpsIntervals[gpsIntervalIndex] * 1000;
        gpsWindowOpen   = false;
        lastUsbCheck    = 0;
    }

    void wake() {
        setCpuFrequencyMhz(240);
        asleep          = false;
        bootButtonHeld  = true;
        toastText       = "";
        TDeckPro_Input::allowLight(true);
        partialRefreshes = FULL_REFRESH_EVERY;
        drawScreen();
        TDeckPro_Input::discard(true);              // this key or touch only wakes the screen
        lastActivity    = millis();
        logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "TDeckPro", "Screen awake");
    }

    // ------------------------------------------------------------ public

    void begin() {
        preferences.begin("tdeckpro", false);
        vibration           = preferences.getBool("vibration", true);
        sleepIndex          = min<uint8_t>(preferences.getUChar("sleep", 0), sizeof(sleepTimes) / sizeof(sleepTimes[0]) - 1);
        gpsIntervalIndex    = min<uint8_t>(preferences.getUChar("gpsInterval", 1), sizeof(gpsIntervals) - 1);
        panel = new GxEPD2_310_GDEQ031T10(EPD_CS, EPD_DC, TDeckPro_Board::isV11() ? EPD_RST_V11 : -1, EPD_BUSY);
        panel->selectSPI(SPI, SPISettings(4000000, MSBFIRST, SPI_MODE0));       // same bus as LoRa
        panel->init(0, true, 20, false);
        canvas.setColorDepth(1);
        if (canvas.createSprite(SCREEN_W, SCREEN_H) == nullptr) logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "TDeckPro", "No memory for the display");
        canvas.setTextWrap(false);
        panel->setBusyCallback([](const void*) {       // the refresh takes 0.7 s: keys and touches are not lost
            if (uiStarted) TDeckPro_Input::poll();
            delay(1);
        });
    }

    void start() {
        TDeckPro_Input::setup();
        uiStarted       = true;
        currentBeacon   = &Config.beacons[myBeaconsIndex];
        knownMessages   = MSG_Utils::getNumAPRSMessages();
        BATTERY_Utils::monitor();
        partialRefreshes = FULL_REFRESH_EVERY;
        drawScreen();
        lastActivity    = millis();
    }

    void loop() {
        const int messages = MSG_Utils::getNumAPRSMessages();
        if (messages != knownMessages) {
            if (messages > knownMessages && vibration) TDeckPro_Board::vibrate();
            if (asleep && messages > knownMessages) {      // only a message for us changes the sleeping screen
                setCpuFrequencyMhz(240);
                drawSleepScreen();
                setCpuFrequencyMhz(80);
            }
            knownMessages = messages;
            if (screen == SCREEN_MESSAGE_LIST && messages > 0) MSG_Utils::loadMessagesFromMemory(0);
            if (screen == SCREEN_MESSAGE_LIST || screen == SCREEN_MESSAGES || screen == SCREEN_APRS || screen == SCREEN_LAUNCHER || screen == SCREEN_APRS_MENU) needsDraw = true;
        }

        const bool pressed = TDeckPro_Board::bootButtonPressed();
        const bool newPress = pressed && !bootButtonHeld;
        bootButtonHeld = pressed;
        if (asleep) {
            TDeckPro_Input::poll();
            if (newPress || TDeckPro_Input::lastActivity() > sleepStart) wake();
            return;
        }
        if (newPress) {
            lastActivity = millis();
            if (screen == SCREEN_LAUNCHER) {        // BOOT goes to the launcher, and from there to sleep
                goToSleep();
                return;
            }
            go(SCREEN_LAUNCHER);
        }
        readInputs();
        lastActivity = max(lastActivity, TDeckPro_Input::lastActivity());

        if (toastVisible && millis() - toastTime > TOAST_TIME) {
            toastVisible    = false;
            needsDraw       = true;
        }
        if (!needsDraw && millis() - lastLiveCheck > LIVE_INTERVAL) {
            lastLiveCheck   = millis();
            needsDraw       = getLiveData() != liveData;
        }
        if (needsDraw) drawScreen();
        if (sleepTimes[sleepIndex] != 0 && !bluetoothActive && millis() - lastActivity > sleepTimes[sleepIndex] * 1000UL) goToSleep();
    }

    void sleepIfPossible() {
        if (!asleep || bluetoothActive || operationDone || transmitFlag) return;
        if (MSG_Utils::hasMessagesToSend()) return;
        if (lastUsbCheck == 0 || millis() - lastUsbCheck > 5000) {
            usbPresent      = BQ_Power::usbConnected();
            lastUsbCheck    = millis();
        }
        if (usbPresent) {               // light sleep closes the USB port: no logs, no upload
            delay(10);
            return;
        }

        const uint32_t interval = gpsIntervals[gpsIntervalIndex] * 1000;
        if (!disableGPS && !gpsWindowOpen && (int32_t)(millis() - nextGpsRead) >= 0) {
            gpsWindowOpen   = true;
            gpsWindowStart  = millis();
        }
        if (gpsWindowOpen) {            // awake until the main loop has used a fresh position (all its sentences)
            const uint32_t windowTime = millis() - gpsWindowStart;
            const bool fresh = gps.location.isValid() && gps.location.age() + 250 < windowTime && gps.location.age() > 200;
            if (!fresh && windowTime < GPS_WINDOW_MAX) return;
            gpsWindowOpen   = false;
            nextGpsRead     = gpsWindowStart + interval;
        }
        int32_t sleepTime = disableGPS ? interval : (int32_t)(nextGpsRead - millis());
        if (MSG_Utils::hasAcksPending()) sleepTime = min(sleepTime, (int32_t)10000);
        if (sleepTime < 20) return;
        if (TDeckPro_Board::lightSleep(sleepTime)) wake();
    }

    void stationHeard(const APRSPacket& packet) {
        addStation(packet);
    }

    void messageReceived(const String& sender, const String& message) {
        const uint32_t before = reportCounter;
        messageAnswer(sender, message);
        if (reportCounter != before && screen == SCREEN_REPORT) needsDraw = true;
    }

    void weatherReceived(const String& place, const String& summary, const String& temperature, const String& pressure, const String& humidity, const String& wind) {
        weatherAnswer(place, summary, temperature, pressure, humidity, wind);
        if (screen == SCREEN_REPORTS || screen == SCREEN_REPORT) {
            needsDraw = true;
        } else {
            toast("Weather report received");
        }
    }

    void showPoweredOff() {
        const String line1 = "Powered off";
        const String line2 = "Press BOOT to start";
        const String* const lines[] = {&line1, &line2};
        partialRefreshes = FULL_REFRESH_EVERY;
        screen = SCREEN_LAUNCHER;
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
    if (message == toastText && toastTime != 0 && millis() - toastTime < 60 * 1000) return;     // warnings repeated every second
    EPAPER_UI::toast(message);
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
