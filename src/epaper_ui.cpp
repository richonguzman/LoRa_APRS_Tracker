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

#ifdef T5S3_EPAPER

#include <APRSPacketLib.h>
#include <Preferences.h>
#include <functional>
#include <TinyGPS++.h>
#include <logger.h>
#include <vector>
#include <M5GFX.h>
#include <lgfx/v1/platforms/esp32/Bus_EPD.h>
#include <lgfx/v1/platforms/esp32/Panel_EPD.hpp>
#include "configuration.h"
#include "station_utils.h"
#include "battery_utils.h"
#include "power_utils.h"
#include "t5s3_board.h"
#include "lora_utils.h"
#include "epaper_ui.h"
#include "msg_utils.h"
#include "display.h"
#include "TimeLib.h"
#include "utils.h"
#include "winlink_utils.h"

#define SCREEN_W            540
#define SCREEN_H            960
#define HEADER_H            44
#define HEADER_TEXT_Y       25          // center of the banner texts, a bit below the middle
#define MARGIN              20
#define KEYBOARD_Y          570
#define KEY_H               78
#define MESSAGES_PER_PAGE   7
#define APRS_MSG_MAX        67
#define HEARD_STATIONS_MAX  10
#define RTC_SYNC_TIME       (24 * 60 * 60 * 1000UL)
#define REPORT_WAIT_TIME    (2 * 60 * 1000)     // after this "No answer" is shown
#define REPORT_LATE_TIME    (10 * 60 * 1000)    // and until this a late answer is still accepted
#define TOAST_TIME          3000
#define GPS_WINDOW_MAX      1500        // max time awake waiting for a fresh GPS position

#define BLACK_              0x000000u
#define WHITE_              0xFFFFFFu
#define GREY_               0xD8D8D8u

using lgfx::epd_mode_t;

extern Configuration            Config;
extern logging::Logger          logger;
extern TinyGPSPlus              gps;
extern Beacon                   *currentBeacon;
extern uint8_t                  myBeaconsIndex;
extern int                      myBeaconsSize;
extern uint8_t                  loraIndex;
extern LoraType                 *currentLoRaType;
extern bool                     sendUpdate;
extern bool                     statusUpdate;
extern uint32_t                 statusTime;
extern bool                     sendStartTelemetry;
extern bool                     bluetoothActive;
extern bool                     disableGPS;
extern bool                     operationDone;
extern bool                     digipeaterActive;
extern bool                     sosActive;
extern uint8_t                  winlinkStatus;          // 0 = no session, 1-4 = login steps, 5 = logged
extern bool                     winlinkCommentState;
extern uint32_t                 lastChallengeTime;
extern std::vector<String>      loadedWLNKMails;
extern bool                     sendStandingUpdate;
extern bool                     transmitFlag;
extern uint32_t                 lastTxTime;
extern String                   versionNumber;
extern String                   versionDate;
extern std::vector<String>      loadedAPRSMessages;
extern const char*              symbolArray[];
extern int                      symbolArraySize;
extern const uint8_t            *symbolsAPRS[];


// ---------------------------------------------------------------- panel

volatile bool epdFrameDone = true;      // written by the M5GFX refresh task

class EpaperBus : public lgfx::Bus_EPD {
public:
    // the refresh task only reports here: power rails are switched over I2C from the main loop
    bool powerControl(bool powerOn) override {
        epdFrameDone = !powerOn;
        return true;
    }
};

class EpaperDisplay : public lgfx::LGFX_Device {
public:
    EpaperDisplay() {
        auto busConfig = bus.config();
        busConfig.bus_speed     = 16000000;
        busConfig.bus_width     = 8;
        busConfig.pin_data[0]   = EPD_D0;
        busConfig.pin_data[1]   = EPD_D1;
        busConfig.pin_data[2]   = EPD_D2;
        busConfig.pin_data[3]   = EPD_D3;
        busConfig.pin_data[4]   = EPD_D4;
        busConfig.pin_data[5]   = EPD_D5;
        busConfig.pin_data[6]   = EPD_D6;
        busConfig.pin_data[7]   = EPD_D7;
        busConfig.pin_pwr       = BOARD_SDCARD_CS;  // the driver needs a valid pin here. LilyGo examples use GPIO1 = LoRa RST !!!
        busConfig.pin_oe        = BOARD_SDCARD_CS;
        busConfig.pin_sph       = EPD_STH;
        busConfig.pin_spv       = EPD_STV;
        busConfig.pin_le        = EPD_LE;
        busConfig.pin_cl        = EPD_CKH;
        busConfig.pin_ckv       = EPD_CKV;
        bus.config(busConfig);
        panel.setBus(&bus);

        auto detailConfig = panel.config_detail();
        detailConfig.line_padding = 8;
        panel.config_detail(detailConfig);

        auto panelConfig = panel.config();
        panelConfig.memory_width    = SCREEN_H;
        panelConfig.panel_width     = SCREEN_H;
        panelConfig.memory_height   = SCREEN_W;
        panelConfig.panel_height    = SCREEN_W;
        panelConfig.offset_rotation = 3;            // portrait
        panelConfig.offset_x        = 0;
        panelConfig.offset_y        = 0;
        panelConfig.bus_shared      = false;
        panel.config(panelConfig);
        setPanel(&panel);
    }
private:
    EpaperBus       bus;
    lgfx::Panel_EPD panel;
};

EpaperDisplay   epd;
bool            epdReady        = false;
bool            epdRailsOn      = false;
uint32_t        epdLastPresent  = 0;
uint8_t         drawsSinceClean = 0;


// ---------------------------------------------------------------- state

enum Screen {
    SCREEN_LAUNCHER, SCREEN_SETTINGS, SCREEN_APP2, SCREEN_APP3, SCREEN_APP4, SCREEN_APRS, SCREEN_APRS_MENU,
    SCREEN_MESSAGES, SCREEN_MESSAGE_LIST, SCREEN_MESSAGE, SCREEN_THURSDAY, SCREEN_EDITOR, SCREEN_CONFIRM,
    SCREEN_CHOICE, SCREEN_CONFIG, SCREEN_CONFIG_STATION, SCREEN_CONFIG_SYMBOL, SCREEN_CONFIG_BEACON, SCREEN_CONFIG_LORA,
    SCREEN_CONFIG_BATTERY, SCREEN_CONFIG_BLUETOOTH, SCREEN_CONFIG_MAIL, SCREEN_EXTRAS,
    SCREEN_STATIONS, SCREEN_STATION, SCREEN_REPORTS, SCREEN_REPORT, SCREEN_FREQUENCY,
    SCREEN_WINLINK, SCREEN_WL_LOGIN, SCREEN_WL_MAILBOX, SCREEN_WL_MAIL, SCREEN_WL_COMPOSE, SCREEN_WL_SAVED, SCREEN_WL_SAVED_MAIL, SCREEN_WL_ALIAS     // last ones: see winlinkScreen()
};

enum EditorMode {
    EDITOR_TEXT,
    EDITOR_CALLSIGN,                // only A-Z, 0-9 and "-"
    EDITOR_NUMBER
};

struct Button {
    int16_t x, y, w, h;
    std::function<void()> action;
};

struct Editor {
    String  title;
    String  label;
    String  text;
    size_t  maxLength;
    EditorMode mode;
    bool    allowEmpty;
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

struct Choice {
    String  title;
    std::vector<String> options;
    int     current;
    Screen  backScreen;
    std::function<void(int)> done;
};

struct HeardStation {
    APRSPacket  packet;             // last one received
    uint32_t    time;
    bool        hasPosition;        // position and comment are kept when other kinds of packets arrive
    float       latitude;
    float       longitude;
    int         speed;
    int         course;
    int         altitude;
    String      symbol;
    String      overlay;
    String      comment;
    String      status;
};

enum ReportType { REPORT_WEATHER, REPORT_HOSPITAL, REPORT_POLICE, REPORT_FIRE, REPORT_COUNT, REPORT_EMAIL = REPORT_COUNT, REPORT_NONE };

struct Report {
    const char* name;
    const char* service;
    const char* query;
    bool        waiting;            // requested and not answered yet
    uint32_t    requestTime;
    uint32_t    answerTime;
    std::vector<String> lines;      // last answer, empty = never answered
};

Report reports[REPORT_COUNT] = {
    {"Weather",                 "CE2RXU-15",    "wrl",          false, 0, 0, {}},
    {"Nearest hospital",        "9M2PJU-4",     "hospital",     false, 0, 0, {}},
    {"Nearest police",          "9M2PJU-4",     "police",       false, 0, 0, {}},
    {"Nearest fire station",    "9M2PJU-4",     "fire_station", false, 0, 0, {}}
};
Screen          stationsBackScreen  = SCREEN_APRS_MENU;     // the list opens from two screens
uint32_t        lastRtcSync         = 0;        // 0 = not yet since the board started
uint8_t         selectedReport      = 0;

struct Mail {                       // mail being written: it is sent when it is complete
    int     replyTo;                // mail number, 0 = new mail
    String  addressee;
    String  subject;
    std::vector<String> lines;
};

Mail            mail;
int             mailNumber          = 0;        // mail in the server
int             savedMailPage       = 0;
int             savedMailIndex      = 0;
int             knownMails          = 0;
bool            lastArrivalIsMail   = false;    // for the sleeping screen

uint32_t        reportCounter       = 0;
uint8_t         botRequest          = REPORT_NONE;      // the 9M2PJU-4 answers do not say what they answer: one request at a time
uint32_t        botRequestTime      = 0;
bool            botAnswered         = true;

const uint8_t   lightLevels[]       = {0, 20, 90, 255};
const char*     lightNames[]        = {"Off", "Low", "Mid", "Max"};
const uint16_t  sleepTimes[]        = {30, 60, 300, 0};         // seconds, 0 = never
const char*     sleepNames[]        = {"30 s", "1 min", "5 min", "Never"};
const uint8_t   gpsIntervals[]      = {10, 30, 60};             // seconds

Preferences     preferences;
uint8_t         lightIndex          = 0;
uint8_t         sleepIndex          = 0;
uint8_t         gpsIntervalIndex    = 1;

bool            uiStarted           = false;
Screen          screen              = SCREEN_LAUNCHER;
Screen          drawnScreen         = SCREEN_LAUNCHER;
std::vector<Button> buttons;
Editor          editor;
Confirm         confirmBox;
Choice          choice;
int             messagePage         = 0;
int             messageIndex        = 0;
int             knownMessages       = 0;
uint8_t         keyboardLayer       = 0;        // 0 = lower case, 1 = upper case, 2 = symbols

std::vector<HeardStation> heardStations;         // newest first
uint32_t        heardCounter        = 0;
String          selectedStation     = "";

bool            touchDown           = false;
uint32_t        touchLastSeen       = 0;
uint32_t        lastInputPoll       = 0;
uint32_t        lastActivity        = 0;
bool            buttonsHeld         = true;     // buttons must be released before they are read again
bool            homeHeld            = false;

String          toastText           = "";
uint32_t        toastTime           = 0;
bool            toastVisible        = false;

String          liveData            = "";       // what is on the APRS / launcher screen now
uint32_t        lastLiveCheck       = 0;

bool            asleep              = false;
bool            usbPresent          = true;
uint32_t        lastUsbCheck        = 0;
uint32_t        nextGpsRead         = 0;
uint32_t        gpsWindowStart      = 0;
bool            gpsWindowOpen       = false;


namespace EPAPER_UI {

    void go(Screen newScreen);
    void drawScreen(bool clean = false);
    void openEditor(const Editor& newEditor);
    void wake();

    // ------------------------------------------------------------ refresh

    void beginDraw(epd_mode_t mode) {       // mode goes first: it also defines how greys are drawn
        epd.setEpdMode(mode);
        epd.startWrite();
    }

    void present() {
        epd.endWrite();
        if (!epdRailsOn) {
            epdRailsOn = T5S3_Board::epdPower(true);
            if (!epdRailsOn) return;
        }
        epdFrameDone    = false;
        epdLastPresent  = millis();
        epd.display();
    }

    void checkRails() {                     // rails off once the refresh task has finished
        if (epdRailsOn && epdFrameDone && millis() - epdLastPresent > 200) {
            T5S3_Board::epdPower(false);
            epdRailsOn = false;
        }
    }

    void waitRefresh() {
        while (epdRailsOn && millis() - epdLastPresent < 5000) {
            checkRails();
            delay(5);
        }
        if (epdRailsOn) {
            T5S3_Board::epdPower(false);
            epdRailsOn = false;
        }
    }

    // ------------------------------------------------------------ drawing helpers

    void text(const String& value, int x, int y, const lgfx::IFont* font, lgfx::textdatum_t datum = lgfx::textdatum_t::middle_left, uint32_t color = BLACK_) {
        epd.setFont(font);
        epd.setTextDatum(datum);
        epd.setTextColor(color);
        epd.drawString(value.c_str(), x, y);
    }

    int wrappedText(const String& value, int x, int y, int width, int lineHeight, int maxLines, const lgfx::IFont* font) {
        epd.setFont(font);
        epd.setTextDatum(lgfx::textdatum_t::top_left);
        epd.setTextColor(BLACK_);
        int start = 0;
        int length = value.length();
        for (int line = 0; line < maxLines && start < length; line++) {
            int end = start;
            int lastSpace = -1;
            while (end < length && epd.textWidth(value.substring(start, end + 1).c_str()) <= width) {
                if (value[end] == ' ') lastSpace = end;
                end++;
            }
            if (end < length && lastSpace > start) end = lastSpace + 1;     // cut in the last space of the line
            if (end == start) end++;
            epd.drawString(value.substring(start, end).c_str(), x, y);
            y += lineHeight;
            start = end;
        }
        return y;
    }

    void addButton(int x, int y, int w, int h, std::function<void()> action) {
        buttons.push_back({(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, action});
    }

    void drawBox(int x, int y, int w, int h, const String& label, bool filled, const lgfx::IFont* font) {
        if (filled) {
            epd.fillRoundRect(x, y, w, h, 12, BLACK_);
        } else {
            epd.fillRoundRect(x, y, w, h, 12, WHITE_);
            epd.drawRoundRect(x, y, w, h, 12, BLACK_);
            epd.drawRoundRect(x + 1, y + 1, w - 2, h - 2, 11, BLACK_);
        }
        text(label, x + w / 2, y + h / 2, font, lgfx::textdatum_t::middle_center, filled ? WHITE_ : BLACK_);
    }

    void button(int x, int y, int w, int h, const String& label, std::function<void()> action, bool filled = false) {
        drawBox(x, y, w, h, label, filled, &fonts::FreeSansBold12pt7b);
        addButton(x, y, w, h, action);
    }

    String fitText(const String& value, int width, const lgfx::IFont* font) {
        epd.setFont(font);
        if (epd.textWidth(value.c_str()) <= width) return value;
        String fitted = value;
        while (fitted.length() > 0 && epd.textWidth((fitted + "...").c_str()) > width) fitted.remove(fitted.length() - 1);
        return fitted + "...";
    }

    void row(int y, int h, const String& label, const String& value, std::function<void()> action, bool enabled = true) {
        const uint32_t color = enabled ? BLACK_ : 0x888888u;
        text(label, MARGIN + 8, y + h / 2, &fonts::FreeSansBold12pt7b, lgfx::textdatum_t::middle_left, color);
        epd.setFont(&fonts::FreeSansBold12pt7b);
        const int valueWidth = SCREEN_W - 2 * MARGIN - 36 - epd.textWidth(label.c_str());
        if (value != "") text(fitText(value, valueWidth, &fonts::FreeSans12pt7b), SCREEN_W - MARGIN - 8, y + h / 2, &fonts::FreeSans12pt7b, lgfx::textdatum_t::middle_right, color);
        epd.drawFastHLine(MARGIN, y + h - 1, SCREEN_W - 2 * MARGIN, BLACK_);
        if (action != nullptr) addButton(0, y, SCREEN_W, h, action);
    }

    String batteryLabel() {
        float voltage = BATTERY_Utils::getBatteryInfoVoltage().toFloat();
        if (voltage < 1.5) return "";
        String percent = BATTERY_Utils::getPercentVoltageBattery(voltage);
        percent.trim();
        return percent;
    }

    void drawBattery() {                    // battery shape filled up to its charge, on the black banner
        const int w     = 44;
        const int h     = 24;
        const int tip   = 4;
        const int gap   = 3;                // outline (1px) + black line around the charged part
        const int x     = SCREEN_W - 8 - w - tip;
        const int y     = 11;
        epd.fillRect(x, y, w + tip, h, BLACK_);
        String label = batteryLabel();
        if (label == "") return;            // no reading
        epd.drawRoundRect(x, y, w, h, 5, WHITE_);
        epd.fillRect(x + w, y + 8, tip - 1, h - 16, WHITE_);
        epd.drawFastVLine(x + w + tip - 1, y + 9, h - 18, WHITE_);      // softer corners
        const int inside    = w - 2 * gap;
        const int level     = inside * constrain((int)label.toInt(), 0, 100) / 100;
        if (level > 0) epd.fillRoundRect(x + gap, y + gap, level, h - 2 * gap, level > 6 ? 3 : 0, WHITE_);
    }

    void header(const String& title, bool hasBack, Screen backScreen = SCREEN_LAUNCHER) {
        epd.fillRect(0, 0, SCREEN_W, HEADER_H, BLACK_);
        int x = MARGIN;
        if (hasBack) {
            epd.fillTriangle(MARGIN, HEADER_TEXT_Y, MARGIN + 20, HEADER_TEXT_Y - 16, MARGIN + 20, HEADER_TEXT_Y + 16, WHITE_);
            addButton(0, 0, 120, HEADER_H + 16, [backScreen]() { go(backScreen); });
            x = 64;
        }
        text(fitText(title, SCREEN_W - 80 - x, &fonts::FreeSansBold18pt7b), x, HEADER_TEXT_Y, &fonts::FreeSansBold18pt7b, lgfx::textdatum_t::middle_left, WHITE_);
        drawBattery();
    }

    void drawBitmap(const uint8_t* bitmap, int x, int y, int scale) {
        for (int line = 0; line < 14; line++) {
            for (int column = 0; column < 16; column++) {
                if (bitmap[line * 2 + column / 8] & (0x80 >> (column % 8))) epd.fillRect(x + column * scale, y + line * scale, scale, scale, BLACK_);
            }
        }
    }

    void drawSymbol(int x, int y, int scale) {
        for (int i = 0; i < symbolArraySize; i++) {
            if (currentBeacon->symbol != symbolArray[i]) continue;
            drawBitmap(symbolsAPRS[i], x, y, scale);
            return;
        }
        text(currentBeacon->symbol, x + 8 * scale, y + 7 * scale, &fonts::FreeSansBold24pt7b, lgfx::textdatum_t::middle_center);
    }

    // ------------------------------------------------------------ toast

    void drawToast() {
        beginDraw(epd_mode_t::epd_fast);
        epd.fillRect(MARGIN, HEADER_H + 8, SCREEN_W - 2 * MARGIN, 96, WHITE_);
        for (int i = 0; i < 4; i++) epd.drawRect(MARGIN + i, HEADER_H + 8 + i, SCREEN_W - 2 * MARGIN - 2 * i, 96 - 2 * i, BLACK_);
        wrappedText(toastText, MARGIN + 16, HEADER_H + 24, SCREEN_W - 2 * MARGIN - 32, 32, 2, &fonts::FreeSansBold12pt7b);
        present();
    }

    void toast(const String& value) {
        if (asleep || value == "") return;
        toastText       = value;
        toastTime       = millis();
        toastVisible    = true;
        drawToast();
    }

    // ------------------------------------------------------------ screens

    bool callsignMissing() {
        return APRSPacketLib::checkNocall(currentBeacon->callsign);
    }

    String loraLabel() {
        return "F" + String(loraIndex + 1) + "  " + String(currentLoRaType->frequency / 1000000.0, 3);
    }

    void tile(int column, int line, const String& title, const String& subtitle, Screen target) {
        const int size  = 240;
        const int x     = MARGIN + column * (size + 20);
        const int y     = 330 + line * (size + 20);
        epd.fillRoundRect(x, y, size, size, 20, WHITE_);
        for (int i = 0; i < 3; i++) epd.drawRoundRect(x + i, y + i, size - 2 * i, size - 2 * i, 20 - i, BLACK_);
        text(title, x + size / 2, y + size / 2 - 16, &fonts::FreeSansBold18pt7b, lgfx::textdatum_t::middle_center);
        text(subtitle, x + size / 2, y + size / 2 + 32, &fonts::FreeSans12pt7b, lgfx::textdatum_t::middle_center);
        addButton(x, y, size, size, [target]() { go(target); });
    }

    void drawDateTime(int x, int y, const lgfx::IFont* font) {      // date on the left, UTC time from the middle of the screen
        const time_t timeNow = now();
        text(Utils::createDateString(timeNow), x, y, font);
        text(Utils::createTimeString(timeNow).substring(0, 5) + " (UTC)", SCREEN_W / 2, y, font);
    }

    void drawLauncherLive() {
        epd.fillRect(0, HEADER_H, SCREEN_W, 232 - HEADER_H, WHITE_);
        drawDateTime(28, 95, &fonts::FreeSansBold18pt7b);
        if (callsignMissing()) {
            text("Set your callsign in LoRa APRS > Menu", SCREEN_W / 2, 170, &fonts::FreeSansBold12pt7b, lgfx::textdatum_t::middle_center);
        } else {
            text(currentBeacon->callsign, SCREEN_W / 2, 170, &fonts::FreeSansBold24pt7b, lgfx::textdatum_t::middle_center);
        }
    }

    void drawLauncher() {
        header("LoRa APRS Tracker", false);
        drawLauncherLive();
        drawBox(MARGIN, 250, SCREEN_W - 2 * MARGIN, 48, "Board Settings", false, &fonts::FreeSansBold12pt7b);
        addButton(0, 238, SCREEN_W, 76, []() { go(SCREEN_SETTINGS); });     // touch area is taller than the drawing
        tile(0, 0, "LoRa APRS", "Tracker", SCREEN_APRS);
        int messages = MSG_Utils::getNumAPRSMessages();
        if (messages > 0) text(String(messages) + (messages == 1 ? " message" : " messages"), MARGIN + 120, 330 + 205, &fonts::FreeSans12pt7b, lgfx::textdatum_t::middle_center);
        tile(1, 0, "App 2", "coming soon", SCREEN_APP2);
        tile(0, 1, "App 3", "coming soon", SCREEN_APP3);
        tile(1, 1, "App 4", "coming soon", SCREEN_APP4);
        text("v" + versionNumber + "  " + versionDate, SCREEN_W / 2, 910, &fonts::FreeSans9pt7b, lgfx::textdatum_t::middle_center);
    }

    void drawPlaceholder(const String& title) {
        header(title, true);
        text("Coming soon", SCREEN_W / 2, SCREEN_H / 2, &fonts::FreeSansBold24pt7b, lgfx::textdatum_t::middle_center);
        text("APRS keeps running in the background", SCREEN_W / 2, SCREEN_H / 2 + 60, &fonts::FreeSans12pt7b, lgfx::textdatum_t::middle_center);
    }

    void restart(const String& reason) {
        beginDraw(epd_mode_t::epd_quality);
        epd.fillScreen(WHITE_);
        text(reason, SCREEN_W / 2, SCREEN_H / 2 - 30, &fonts::FreeSansBold18pt7b, lgfx::textdatum_t::middle_center);
        text("Restarting...", SCREEN_W / 2, SCREEN_H / 2 + 30, &fonts::FreeSans12pt7b, lgfx::textdatum_t::middle_center);
        present();
        waitRefresh();
        ESP.restart();
    }

    void askConfirm(const String& title, const String& value, std::function<void()> action) {
        confirmBox = {title, value, screen, action};
        go(SCREEN_CONFIRM);
    }

    void drawSettings() {
        const int rowH  = 68;
        int y           = HEADER_H + 8;
        header("Board Settings", true);
        row(y, rowH, "GPS", Config.disableGPS ? "Off" : "On", []() {
            askConfirm("GPS", Config.disableGPS ? "Turn GPS on and restart?" : "Turn GPS off and restart?", []() {
                Config.disableGPS = !Config.disableGPS;
                Config.writeFile();
                restart("GPS changed");
            });
        });
        y += rowH;
        row(y, rowH, "GPS check while asleep", String(gpsIntervals[gpsIntervalIndex]) + " s", []() {
            gpsIntervalIndex = (gpsIntervalIndex + 1) % sizeof(gpsIntervals);
            preferences.putUChar("gpsInterval", gpsIntervalIndex);
            drawScreen();
        });
        y += rowH;
        row(y, rowH, "Sleep after", sleepNames[sleepIndex], []() {
            sleepIndex = (sleepIndex + 1) % (sizeof(sleepTimes) / sizeof(sleepTimes[0]));
            preferences.putUChar("sleep", sleepIndex);
            drawScreen();
        });
        y += rowH;
        row(y, rowH, "Front light", lightNames[lightIndex], []() {
            lightIndex = (lightIndex + 1) % sizeof(lightLevels);
            preferences.putUChar("light", lightIndex);
            T5S3_Board::setBacklight(lightLevels[lightIndex]);
            drawScreen();
        });
        y += rowH;
        String battery = BATTERY_Utils::getBatteryInfoVoltage() + " V   " + String(T5S3_Board::batteryCurrent()) + " mA";
        row(y, rowH, "Battery", battery, nullptr);

        button(MARGIN, 860, 240, 76, "Restart", []() {
            askConfirm("Restart", "Restart the tracker?", []() { restart("See you soon"); });
        });
        button(SCREEN_W - MARGIN - 240, 860, 240, 76, "Power off", []() {
            askConfirm("Power off", "LoRa and GPS stop too. Press BOOT to start again.", []() { POWER_Utils::shutdown(); });
        }, true);
    }

    void drawAprsLive() {
        epd.fillRect(0, HEADER_H, SCREEN_W, 732 - HEADER_H, WHITE_);
        text(callsignMissing() ? "NO CALLSIGN" : currentBeacon->callsign, MARGIN, 130, &fonts::FreeSansBold24pt7b);
        drawSymbol(SCREEN_W - MARGIN - 64, 98, 4);
        drawDateTime(MARGIN, 190, &fonts::FreeSans12pt7b);
        epd.drawFastHLine(MARGIN, 220, SCREEN_W - 2 * MARGIN, BLACK_);

        if (disableGPS) {
            text("GPS off", MARGIN, 280, &fonts::FreeSansBold18pt7b);
        } else if (!gps.location.isValid()) {
            text("Waiting for GPS...", MARGIN, 280, &fonts::FreeSansBold18pt7b);
            text("Satellites: " + String(gps.satellites.value()), MARGIN, 335, &fonts::FreeSans12pt7b);
        } else {
            double latitude     = gps.location.lat();
            double longitude    = gps.location.lng();
            text(String(latitude, 4) + "   " + String(longitude, 4), MARGIN, 265, &fonts::FreeSansBold18pt7b);
            text("Locator  " + String(Utils::getMaidenheadLocator(latitude, longitude, 8)), MARGIN, 320, &fonts::FreeSans12pt7b);
            text("Satellites  " + String(gps.satellites.value()), 300, 320, &fonts::FreeSans12pt7b);

            const String values[]   = {String(gps.speed.kmph(), 0), String(gps.altitude.meters(), 0), gps.speed.kmph() < 1 ? String("---") : String(gps.course.deg(), 0)};
            const char* names[]     = {"km/h", "m altitude", "course"};
            for (int i = 0; i < 3; i++) {
                int center = MARGIN + 83 + i * 167;
                text(values[i], center, 410, &fonts::FreeSansBold24pt7b, lgfx::textdatum_t::middle_center);
                text(names[i], center, 460, &fonts::FreeSans12pt7b, lgfx::textdatum_t::middle_center);
            }
        }
        epd.drawFastHLine(MARGIN, 505, SCREEN_W - 2 * MARGIN, BLACK_);
        text("LoRa", MARGIN, 540, &fonts::FreeSansBold12pt7b);
        text(loraLabel() + " MHz", 180, 540, &fonts::FreeSans12pt7b);
        text("Last Rx", MARGIN, 585, &fonts::FreeSansBold12pt7b);
        text(MSG_Utils::getLastHeardTracker(), 180, 585, &fonts::FreeSans12pt7b);
        text("Last Tx", MARGIN, 630, &fonts::FreeSansBold12pt7b);
        text(lastTxTime == 0 ? String("---") : String((millis() - lastTxTime) / 60000) + " min ago", 180, 630, &fonts::FreeSans12pt7b);
        if (winlinkStatus != 0) text("Winlink session open: Smart Beacon paused", MARGIN, 675, &fonts::FreeSansBold9pt7b);
        epd.fillRect(SCREEN_W - MARGIN - 240, 750, 240, 86, WHITE_);        // drawn here to keep the number updated
        drawBox(SCREEN_W - MARGIN - 240, 750, 240, 86, "Messages: " + String(MSG_Utils::getNumAPRSMessages()), false, &fonts::FreeSansBold12pt7b);
    }

    void openStations(Screen backScreen) {
        stationsBackScreen = backScreen;
        go(SCREEN_STATIONS);
    }

    void drawAprs() {
        header("LoRa APRS Tracker", true);
        drawAprsLive();
        button(MARGIN, 750, 240, 86, "Send beacon", []() {
            if (callsignMissing()) {
                toast("Set your callsign first: APRS > Menu > Configuration");
            } else if (disableGPS) {
                toast("GPS is off: no position to send");
            } else {
                sendUpdate = true;
                if (!gps.location.isValid()) toast("Beacon goes out when GPS has a position");
            }
        }, true);
        addButton(SCREEN_W - MARGIN - 240, 750, 240, 86, []() { go(SCREEN_MESSAGES); });
        button(MARGIN, 852, 240, 86, "Menu", []() { go(SCREEN_APRS_MENU); });
        button(SCREEN_W - MARGIN - 240, 852, 240, 86, "Heard Stations", []() { openStations(SCREEN_APRS); });
    }

    const char* winlinkState() {
        if (winlinkStatus == 0) return "";
        return winlinkStatus == 5 ? "Session open" : "Login...";
    }

    void drawAprsMenu() {
        header("APRS menu", true, SCREEN_APRS);
        const int rowH = 110;
        int y = HEADER_H + 10;
        row(y, rowH, "1. Messages", String(MSG_Utils::getNumAPRSMessages()), []() { go(SCREEN_MESSAGES); });
        row(y + rowH, rowH, "2. Configuration", "", []() { go(SCREEN_CONFIG); });
        row(y + 5 * rowH, rowH, "6. Extras", digipeaterActive ? "Digipeater on" : "", []() { go(SCREEN_EXTRAS); });
        row(y + 2 * rowH, rowH, "3. Reports", "", []() { go(SCREEN_REPORTS); });
        row(y + 3 * rowH, rowH, "4. Heard Stations", heardStations.empty() ? String("") : String(heardStations.size()), []() { openStations(SCREEN_APRS_MENU); });
        row(y + 4 * rowH, rowH, "5. Winlink / Mail", winlinkState(), []() { go(SCREEN_WINLINK); });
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

    void sendMessageTo(const String& station, Screen backScreen) {
        openEditor({"To " + station, "Message", "", APRS_MSG_MAX, EDITOR_TEXT, false, "Send", backScreen, [station](const String& value) {
            MSG_Utils::addToOutputBuffer(0, station, value);
            go(SCREEN_MESSAGES);
            toast("Sending to " + station);
        }});
    }

    void writeMessage() {
        if (callsignMissing()) {
            toast("Set your callsign first: APRS > Menu > Configuration");
            return;
        }
        openEditor({"Write message", "To (callsign)", "", 9, EDITOR_CALLSIGN, false, "Next", SCREEN_MESSAGES, [](const String& value) {
            sendMessageTo(value, SCREEN_MESSAGES);
        }});
    }

    void drawMessages() {
        header("Messages", true, SCREEN_APRS);
        const int rowH = 110;
        int y = HEADER_H + 10;
        row(y, rowH, "Read", String(MSG_Utils::getNumAPRSMessages()), openMessages);
        row(y + rowH, rowH, "Write", "", writeMessage);
        row(y + 2 * rowH, rowH, "Delete all", "", []() {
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
        });
        row(y + 3 * rowH, rowH, "APRSThursday", "", []() { go(SCREEN_THURSDAY); });
    }

    void drawMessageList() {
        header("Messages", true, SCREEN_MESSAGES);
        const int rowH  = 104;
        int total       = loadedAPRSMessages.size();
        int pages       = max(1, (total + MESSAGES_PER_PAGE - 1) / MESSAGES_PER_PAGE);
        messagePage     = constrain(messagePage, 0, pages - 1);
        for (int i = 0; i < MESSAGES_PER_PAGE; i++) {
            int index = total - 1 - (messagePage * MESSAGES_PER_PAGE + i);      // newest first
            if (index < 0) break;
            const String& message   = loadedAPRSMessages[index];
            int comma               = message.indexOf(",");
            int y                   = HEADER_H + 8 + i * rowH;
            text(message.substring(0, comma), MARGIN + 8, y + 32, &fonts::FreeSansBold12pt7b);
            String preview          = message.substring(comma + 1);
            preview.trim();
            text(fitText(preview, SCREEN_W - 2 * MARGIN - 16, &fonts::FreeSans12pt7b), MARGIN + 8, y + 70, &fonts::FreeSans12pt7b);
            epd.drawFastHLine(MARGIN, y + rowH - 1, SCREEN_W - 2 * MARGIN, BLACK_);
            addButton(0, y, SCREEN_W, rowH, [index]() {
                messageIndex = index;
                go(SCREEN_MESSAGE);
            });
        }
        if (pages > 1) {
            if (messagePage > 0) button(MARGIN, 866, 150, 76, "Newer", []() { messagePage--; drawScreen(); });
            text(String(messagePage + 1) + " / " + String(pages), SCREEN_W / 2, 904, &fonts::FreeSans12pt7b, lgfx::textdatum_t::middle_center);
            if (messagePage < pages - 1) button(SCREEN_W - MARGIN - 150, 866, 150, 76, "Older", []() { messagePage++; drawScreen(); });
        }
    }

    void drawMessage() {
        header("Message", true, SCREEN_MESSAGE_LIST);
        if (messageIndex < 0 || messageIndex >= (int)loadedAPRSMessages.size()) return;
        const String& message   = loadedAPRSMessages[messageIndex];
        int comma               = message.indexOf(",");
        String sender           = message.substring(0, comma);
        String body             = message.substring(comma + 1);
        body.trim();
        text("From", MARGIN, 125, &fonts::FreeSans12pt7b);
        text(sender, 110, 125, &fonts::FreeSansBold18pt7b);
        epd.drawFastHLine(MARGIN, 165, SCREEN_W - 2 * MARGIN, BLACK_);
        wrappedText(body, MARGIN, 195, SCREEN_W - 2 * MARGIN, 48, 13, &fonts::FreeSans18pt7b);
        button(MARGIN, 852, SCREEN_W - 2 * MARGIN, 86, "Reply", [sender]() {
            if (callsignMissing()) {
                toast("Set your callsign first: APRS > Menu > Configuration");
            } else {
                sendMessageTo(sender, SCREEN_MESSAGE);
            }
        }, true);
    }

    void thursdayMessage(const String& title, const String& station, const String& prefix) {
        if (callsignMissing()) {
            toast("Set your callsign first: APRS > Menu > Configuration");
            return;
        }
        openEditor({title, "Message", "Happy #APRSThursday from LoRa Tracker 73!", APRS_MSG_MAX - prefix.length(), EDITOR_TEXT, false, "Send", SCREEN_THURSDAY, [station, prefix](const String& value) {
            MSG_Utils::addToOutputBuffer(0, station, prefix + value);
            go(SCREEN_THURSDAY);
            toast("Sending to " + station);
        }});
    }

    void thursdayCommand(const String& command, const String& notice) {
        if (callsignMissing()) {
            toast("Set your callsign first: APRS > Menu > Configuration");
            return;
        }
        MSG_Utils::addToOutputBuffer(0, "ANSRVR", command);
        toast(notice);
    }

    void drawThursday() {
        header("APRSThursday", true, SCREEN_MESSAGES);
        const int rowH = 110;
        int y = HEADER_H + 10;
        row(y, rowH, "Check in", "", []() { thursdayMessage("Check in", "APRSPH", "HOTG "); });
        row(y + rowH, rowH, "Join", "", []() { thursdayMessage("Join", "ANSRVR", "CQ HOTG "); });
        row(y + 2 * rowH, rowH, "Unsubscribe", "", []() { thursdayCommand("U HOTG", "Unsubscribing from APRSThursday"); });
        row(y + 3 * rowH, rowH, "Keep subscribed", "+12 h", []() { thursdayCommand("K HOTG", "Subscribed for 12 more hours"); });
    }

    void drawConfirm() {
        header(confirmBox.title, true, confirmBox.backScreen);
        wrappedText(confirmBox.text, MARGIN, 300, SCREEN_W - 2 * MARGIN, 48, 6, &fonts::FreeSans18pt7b);
        button(MARGIN, 620, 240, 96, "Cancel", []() { go(confirmBox.backScreen); });
        button(SCREEN_W - MARGIN - 240, 620, 240, 96, "Confirm", []() {
            auto action = confirmBox.action;        // the action may open another screen
            action();
        }, true);
    }

    // ------------------------------------------------------------ editor + keyboard

    void drawEditorText() {
        epd.fillRect(MARGIN, 150, SCREEN_W - 2 * MARGIN, 300, WHITE_);
        epd.drawRect(MARGIN, 150, SCREEN_W - 2 * MARGIN, 300, BLACK_);
        epd.drawRect(MARGIN + 1, 151, SCREEN_W - 2 * MARGIN - 2, 298, BLACK_);
        wrappedText(editor.text + "_", MARGIN + 16, 170, SCREEN_W - 2 * MARGIN - 32, 48, 5, &fonts::FreeSans18pt7b);
        epd.fillRect(SCREEN_W / 2, 460, SCREEN_W / 2, 40, WHITE_);
        text(String(editor.text.length()) + " / " + String(editor.maxLength), SCREEN_W - MARGIN, 480, &fonts::FreeSans12pt7b, lgfx::textdatum_t::middle_right);
    }

    void refreshEditorText() {
        beginDraw(epd_mode_t::epd_fast);
        drawEditorText();
        present();
    }

    void typeKey(char key) {
        if (editor.text.length() >= editor.maxLength) return;
        editor.text += key;
        if (keyboardLayer == 1 && editor.mode == EDITOR_TEXT) {       // shift is for one letter only
            keyboardLayer = 0;
            drawScreen();
        } else {
            refreshEditorText();
        }
    }

    void key(int x, int y, int w, const String& label, std::function<void()> action, bool filled = false) {
        drawBox(x + 3, y + 4, w - 6, KEY_H - 8, label, filled, label.length() > 1 ? &fonts::FreeSansBold12pt7b : &fonts::FreeSansBold18pt7b);
        addButton(x, y, w, KEY_H, action);
    }

    void keyRow(const char* keys, int x, int y, int w) {
        for (const char* k = keys; *k != 0; k++) {
            char value = *k;
            key(x, y, w, String(value), [value]() { typeKey(value); });
            x += w;
        }
    }

    void setLayer(uint8_t layer) {
        keyboardLayer = layer;
        drawScreen();
    }

    void deleteKey() {
        if (editor.text.length() == 0) return;
        editor.text.remove(editor.text.length() - 1);
        refreshEditorText();
    }

    void enterKey() {
        String value = editor.text;
        value.trim();
        if (value.length() == 0 && !editor.allowEmpty) return;
        auto done = editor.done;                    // it may open another editor
        done(value);
    }

    void drawNumberKeyboard() {
        const int w = SCREEN_W / 3;
        epd.fillRect(0, KEYBOARD_Y, SCREEN_W, SCREEN_H - KEYBOARD_Y, GREY_);
        keyRow("123", 0, KEYBOARD_Y, w);
        keyRow("456", 0, KEYBOARD_Y + KEY_H, w);
        keyRow("789", 0, KEYBOARD_Y + 2 * KEY_H, w);
        keyRow(".0-", 0, KEYBOARD_Y + 3 * KEY_H, w);
        key(0, KEYBOARD_Y + 4 * KEY_H, w, "Del", deleteKey);
        key(w, KEYBOARD_Y + 4 * KEY_H, 2 * w, editor.enterLabel, enterKey, true);
    }

    void drawKeyboard() {
        if (editor.mode == EDITOR_NUMBER) {
            drawNumberKeyboard();
            return;
        }
        const bool callsign = editor.mode == EDITOR_CALLSIGN;
        const char* layers[3][3] = {
            {"qwertyuiop", "asdfghjkl", "zxcvbnm"},
            {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"},
            {"@#$%&*()=+", "!?:;/\\\"'_", "<>[]^`"}
        };
        uint8_t layer = callsign ? 1 : keyboardLayer;
        epd.fillRect(0, KEYBOARD_Y, SCREEN_W, SCREEN_H - KEYBOARD_Y, GREY_);
        keyRow("1234567890", 0, KEYBOARD_Y, 54);
        keyRow(layers[layer][0], 0, KEYBOARD_Y + KEY_H, 54);
        keyRow(layers[layer][1], 27, KEYBOARD_Y + 2 * KEY_H, 54);
        if (!callsign && layer != 2) key(0, KEYBOARD_Y + 3 * KEY_H, 81, "Aa", []() { setLayer(keyboardLayer == 1 ? 0 : 1); }, layer == 1);
        keyRow(layers[layer][2], 81, KEYBOARD_Y + 3 * KEY_H, 54);
        key(459, KEYBOARD_Y + 3 * KEY_H, 81, "Del", deleteKey);

        const int y = KEYBOARD_Y + 4 * KEY_H;
        key(81, y, 54, "-", []() { typeKey('-'); });
        if (!callsign) {
            key(0, y, 81, layer == 2 ? "abc" : "#+=", []() { setLayer(keyboardLayer == 2 ? 0 : 2); });
            key(135, y, 54, ",", []() { typeKey(','); });
            key(189, y, 162, "space", []() { typeKey(' '); });
            key(351, y, 54, ".", []() { typeKey('.'); });
        }
        key(405, y, 135, editor.enterLabel, enterKey, true);
    }

    void drawEditor() {
        header(editor.title, true, editor.backScreen);
        text(editor.label, MARGIN, 115, &fonts::FreeSans12pt7b);
        drawEditorText();
        drawKeyboard();
    }

    void openEditor(const Editor& newEditor) {
        editor          = newEditor;
        keyboardLayer   = 0;
        go(SCREEN_EDITOR);
    }

    // ------------------------------------------------------------ APRS configuration

    void openChoice(const String& title, const std::vector<String>& options, int current, std::function<void(int)> done) {
        choice = {title, options, current, screen, done};
        go(SCREEN_CHOICE);
    }

    void drawChoice() {
        header(choice.title, true, choice.backScreen);
        const int rowH = 84;
        for (int i = 0; i < (int)choice.options.size(); i++) {
            row(HEADER_H + 8 + i * rowH, rowH, choice.options[i], i == choice.current ? "<" : "", [i]() {
                auto done   = choice.done;          // it may open another screen
                Screen back = choice.backScreen;
                screen      = back;
                done(i);
                if (screen == back) drawScreen();
            });
        }
    }

    void saveConfig() {
        if (!Config.writeFile()) logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "T5S3", "Configuration not saved");
    }

    // set() returns false when the value is not valid: the editor stays open
    void configText(const String& title, const String& label, const String& current, size_t maxLength, EditorMode mode, bool allowEmpty, std::function<bool(const String&)> set) {
        Screen back = screen;
        openEditor({title, label, current, maxLength, mode, allowEmpty, "Save", back, [set, back](const String& value) {
            if (!set(value)) {
                toast("Value not valid");
                return;
            }
            saveConfig();
            go(back);
        }});
    }

    void configNumber(const String& title, const String& unit, int* target, int minimum, int maximum) {
        String label = unit + " (" + String(minimum) + " - " + String(maximum) + ")";
        configText(title, label, String(*target), 4, EDITOR_NUMBER, false, [target, minimum, maximum](const String& value) {
            int number = value.toInt();
            if (number < minimum || number > maximum) return false;
            *target = number;
            return true;
        });
    }

    void toggle(bool* target) {
        *target = !*target;
        saveConfig();
        drawScreen();
    }

    const char* onOff(bool value) {
        return value ? "On" : "Off";
    }

    void beaconChanged() {          // same steps as when changing callsign in the other boards
        statusUpdate        = true;     // new status packet and Mic-E check
        statusTime          = millis();
        sendStartTelemetry  = true;
    }

    String profileName(int index) {
        const Beacon& beacon = Config.beacons[index];
        String name = String(index + 1) + ". " + beacon.callsign;
        if (beacon.profileLabel != "") name += "  " + beacon.profileLabel;
        return name;
    }

    void drawConfig() {
        header("Configuration", true, SCREEN_APRS_MENU);
        const int rowH = 110;
        int y = HEADER_H + 10;
        row(y, rowH, "My station", callsignMissing() ? "NOT SET" : currentBeacon->callsign, []() { go(SCREEN_CONFIG_STATION); });
        row(y + rowH, rowH, "Beacon", currentBeacon->smartBeaconActive ? "Smart" : "Fixed", []() { go(SCREEN_CONFIG_BEACON); });
        row(y + 2 * rowH, rowH, "LoRa Frequency", loraLabel() + " MHz", []() { go(SCREEN_CONFIG_LORA); });
        row(y + 3 * rowH, rowH, "Battery + telemetry", "", []() { go(SCREEN_CONFIG_BATTERY); });
        row(y + 4 * rowH, rowH, "Bluetooth", onOff(bluetoothActive), []() { go(SCREEN_CONFIG_BLUETOOTH); });
        row(y + 5 * rowH, rowH, "Mail", "", []() { go(SCREEN_CONFIG_MAIL); });
    }

    void setMicE(const String& value) {
        currentBeacon->micE = value;
        saveConfig();
        beaconChanged();
    }

    const char* miceName(const String& code) {      // APRS101 chapter 10: message bits A/B/C
        if (code == "111") return "Off duty";
        if (code == "110") return "En route";
        if (code == "101") return "In service";
        if (code == "100") return "Returning";
        if (code == "011") return "Committed";
        if (code == "010") return "Special";
        if (code == "001") return "Priority";
        if (code == "000") return "EMERGENCY";
        return "?";
    }

    void editMicE() {
        static const char* codes[]  = {"", "111", "110", "101", "100", "011", "010", "001", "000"};
        int current = 0;
        for (int i = 1; i < 9; i++) if (currentBeacon->micE == codes[i]) current = i;
        openChoice("Mic-E", {"Off (compressed beacon)", "Off duty", "En route", "In service", "Returning", "Committed", "Special", "Priority", "EMERGENCY"}, current, [](int index) {
            if (index == 8) {
                askConfirm("Mic-E", "All your beacons will be sent as EMERGENCY. Are you sure?", []() {
                    setMicE("000");
                    go(SCREEN_CONFIG_STATION);
                });
                return;
            }
            setMicE(codes[index]);
        });
    }

    void drawConfigStation() {
        static const char* ambiguity[] = {"None", "110 m", "1.1 km", "11 km"};
        header("My station", true, SCREEN_CONFIG);
        const int rowH = 92;
        int y = HEADER_H + 8;
        row(y, rowH, "Profile in use", profileName(myBeaconsIndex), []() {
            std::vector<String> names;
            for (int i = 0; i < myBeaconsSize; i++) names.push_back(profileName(i));
            openChoice("Profile", names, myBeaconsIndex, [](int index) {
                myBeaconsIndex  = index;
                currentBeacon   = &Config.beacons[myBeaconsIndex];
                STATION_Utils::saveIndex(0, myBeaconsIndex);
                beaconChanged();
            });
        });
        y += rowH;
        row(y, rowH, "Callsign", callsignMissing() ? "NOT SET" : currentBeacon->callsign, []() {
            configText("Callsign", "With SSID (example: CE2RXU-7)", callsignMissing() ? "" : currentBeacon->callsign, 9, EDITOR_CALLSIGN, false, [](const String& value) {
                if (value.length() < 3 || APRSPacketLib::checkNocall(value)) return false;
                currentBeacon->callsign = value;
                beaconChanged();
                return true;
            });
        });
        y += rowH;
        row(y, rowH, "Profile name", currentBeacon->profileLabel, []() {
            configText("Profile name", "Only for you, it is not sent", currentBeacon->profileLabel, 14, EDITOR_TEXT, true, [](const String& value) {
                currentBeacon->profileLabel = value;
                return true;
            });
        });
        y += rowH;
        row(y, rowH, "Symbol", currentBeacon->symbol, []() { go(SCREEN_CONFIG_SYMBOL); });
        y += rowH;
        row(y, rowH, "Overlay", currentBeacon->overlay, []() {
            configText("Overlay", "/ or \\ or one letter / number", currentBeacon->overlay, 1, EDITOR_TEXT, false, [](const String& value) {
                char overlay = toupper(value[0]);
                if (overlay != '/' && overlay != '\\' && !isalnum(overlay)) return false;
                currentBeacon->overlay = String(overlay);
                return true;
            });
        });
        y += rowH;
        row(y, rowH, "Comment", currentBeacon->comment, []() {
            configText("Comment", "Sent with some of the beacons", currentBeacon->comment, 43, EDITOR_TEXT, true, [](const String& value) {
                currentBeacon->comment = value;
                return true;
            });
        });
        y += rowH;
        row(y, rowH, "Status", currentBeacon->status, []() {
            configText("Status", "Sent once, 10 min after each change", currentBeacon->status, 62, EDITOR_TEXT, true, [](const String& value) {
                currentBeacon->status = value;
                beaconChanged();
                return true;
            });
        });
        y += rowH;
        row(y, rowH, "Mic-E", APRSPacketLib::validateMicE(currentBeacon->micE) ? currentBeacon->micE : String("Off"), editMicE);
        y += rowH;
        row(y, rowH, "Position ambiguity", ambiguity[constrain(currentBeacon->ambiguityLevel, 0, 3)], []() {
            openChoice("Position ambiguity", {"None", "~110 m", "~1.1 km", "~11 km"}, currentBeacon->ambiguityLevel, [](int index) {
                currentBeacon->ambiguityLevel = index;
                saveConfig();
            });
        });
    }

    void drawConfigSymbol() {
        header("Symbol", true, SCREEN_CONFIG_STATION);
        const int size = 125;
        for (int i = 0; i < symbolArraySize; i++) {
            int x = MARGIN + (i % 4) * size;
            int y = HEADER_H + 16 + (i / 4) * size;
            bool selected = currentBeacon->overlay == "/" && currentBeacon->symbol == symbolArray[i];
            for (int border = 0; border < (selected ? 6 : 1); border++) epd.drawRect(x + 4 + border, y + 4 + border, size - 8 - 2 * border, size - 8 - 2 * border, BLACK_);
            drawBitmap(symbolsAPRS[i], x + (size - 64) / 2, y + (size - 56) / 2, 4);
            addButton(x, y, size, size, [i]() {
                currentBeacon->symbol   = symbolArray[i];
                currentBeacon->overlay  = "/";          // these drawings belong to the primary table
                saveConfig();
                go(SCREEN_CONFIG_STATION);
            });
        }
        button(MARGIN, 860, SCREEN_W - 2 * MARGIN, 76, "Other symbol", []() {
            configText("Symbol", "APRS symbol character", currentBeacon->symbol, 1, EDITOR_TEXT, false, [](const String& value) {
                currentBeacon->symbol = value;
                return true;
            });
        });
    }

    void editPath() {
        static const char* paths[] = {"", "WIDE1-1", "WIDE1-1,WIDE2-1", "WIDE2-1"};
        int current = 4;
        for (int i = 0; i < 4; i++) if (Config.path == paths[i]) current = i;
        openChoice("Path", {"Direct (no path)", "WIDE1-1", "WIDE1-1,WIDE2-1", "WIDE2-1", "Other..."}, current, [](int index) {
            if (index < 4) {
                Config.path = paths[index];
                saveConfig();
                return;
            }
            configText("Path", "Separated by commas", Config.path, 30, EDITOR_TEXT, true, [](const String& value) {
                Config.path = value;
                Config.path.toUpperCase();
                return true;
            });
        });
    }

    void drawConfigBeacon() {
        static const char* speeds[] = {"Runner", "Bike", "Car", "Sailboat", "Motorboat"};
        header("Beacon", true, SCREEN_CONFIG);
        const int rowH = 92;
        int y = HEADER_H + 8;
        row(y, rowH, "Smart Beacon", onOff(currentBeacon->smartBeaconActive), []() { toggle(&currentBeacon->smartBeaconActive); });
        y += rowH;
        row(y, rowH, "Smart Beacon type", speeds[currentBeacon->smartBeaconSetting < 5 ? currentBeacon->smartBeaconSetting : 0], []() {
            openChoice("Smart Beacon type", {"Runner (slow)", "Bike (medium)", "Car / motorcycle (fast)", "Sailboat", "Motorboat"}, currentBeacon->smartBeaconSetting, [](int index) {
                currentBeacon->smartBeaconSetting = index;
                saveConfig();
            });
        });
        y += rowH;
        row(y, rowH, "Fixed beacon every", String(Config.nonSmartBeaconRate) + " min", []() { configNumber("Fixed beacon", "Minutes", &Config.nonSmartBeaconRate, 5, 999); });
        y += rowH;
        row(y, rowH, "Beacon if not moving", String(Config.standingUpdateTime) + " min", []() { configNumber("If not moving", "Minutes", &Config.standingUpdateTime, 15, 999); });
        y += rowH;
        row(y, rowH, "Comment every", String(Config.sendCommentAfterXBeacons) + " beacons", []() { configNumber("Comment every", "Beacons", &Config.sendCommentAfterXBeacons, 1, 99); });
        y += rowH;
        row(y, rowH, "Send", Config.sendAltitude ? "Altitude" : "Speed + course", []() { toggle(&Config.sendAltitude); });
        y += rowH;
        row(y, rowH, "Path", Config.path == "" ? String("Direct") : Config.path, editPath);
        y += rowH;
        row(y, rowH, "Remember stations", String(Config.rememberStationTime) + " min", []() { configNumber("Remember stations", "Minutes", &Config.rememberStationTime, 15, 999); });
    }

    String bandwidthLabel(long bandwidth) {                 // 125000 -> "125 kHz", 62500 -> "62.5 kHz"
        return String(bandwidth / 1000.0, bandwidth % 1000 == 0 ? 0 : 1) + " kHz";
    }

    void loraChanged() {
        saveConfig();
        LoRa_Utils::applyLoRaType();
    }

    void drawConfigLoRa() {
        header("LoRa Frequency", true, SCREEN_CONFIG);
        const int rowH = 100;
        int y = HEADER_H + 10;
        row(y, rowH, "Frequency in use", loraLabel() + " MHz", []() { go(SCREEN_FREQUENCY); });
        y += rowH;
        row(y, rowH, "Edit F" + String(loraIndex + 1), String(currentLoRaType->frequency / 1000000.0, 4) + " MHz", []() {
            String label = "MHz (" + String(RADIO_MIN_FREQ / 1000000) + " - " + String(RADIO_MAX_FREQ / 1000000) + ")";
            configText("Frequency F" + String(loraIndex + 1), label, String(currentLoRaType->frequency / 1000000.0, 4), 8, EDITOR_NUMBER, false, [](const String& value) {
                long frequency = lround(value.toDouble() * 1000000.0);
                if (frequency < RADIO_MIN_FREQ || frequency > RADIO_MAX_FREQ) return false;
                currentLoRaType->frequency = frequency;
                LoRa_Utils::applyLoRaType();
                return true;
            });
        });
        y += rowH;
        row(y, rowH, "Spreading factor", "SF" + String(currentLoRaType->spreadingFactor), []() {
            openChoice("Spreading factor", {"SF7", "SF8", "SF9", "SF10", "SF11", "SF12"}, currentLoRaType->spreadingFactor - 7, [](int index) {
                currentLoRaType->spreadingFactor = index + 7;
                loraChanged();
            });
        });
        y += rowH;
        row(y, rowH, "Bandwidth", bandwidthLabel(currentLoRaType->signalBandwidth), []() {
            static const long bandwidths[] = {62500, 125000, 250000, 500000};
            int current = -1;
            for (int i = 0; i < 4; i++) if (currentLoRaType->signalBandwidth == bandwidths[i]) current = i;
            openChoice("Bandwidth", {"62.5 kHz", "125 kHz", "250 kHz", "500 kHz"}, current, [](int index) {
                currentLoRaType->signalBandwidth = bandwidths[index];
                loraChanged();
            });
        });
        y += rowH;
        row(y, rowH, "Coding rate", "4:" + String(currentLoRaType->codingRate4), []() {
            openChoice("Coding rate", {"4:5", "4:6", "4:7", "4:8"}, currentLoRaType->codingRate4 - 5, [](int index) {
                currentLoRaType->codingRate4 = index + 5;
                loraChanged();
            });
        });
        y += rowH;
        row(y, rowH, "Power", String(currentLoRaType->power) + " dBm", []() {
            static const int powers[] = {2, 5, 10, 14, 17, 20, 22};
            int current = -1;
            for (int i = 0; i < 7; i++) if (currentLoRaType->power == powers[i]) current = i;
            openChoice("Power", {"2 dBm", "5 dBm", "10 dBm", "14 dBm", "17 dBm", "20 dBm", "22 dBm"}, current, [](int index) {
                currentLoRaType->power = LoRa_Utils::validPower(powers[index]);
                loraChanged();
            });
        });
        y += rowH;
        row(y, rowH, "Wait for free channel (CAD)", onOff(Config.cadActive), []() { toggle(&Config.cadActive); });
    }

    // box over the LoRa screen to choose the frequency in use
    void drawFrequencyBox() {
        drawConfigLoRa();
        buttons.clear();                        // only the box answers
        const int rowH  = 100;
        const int count = Config.loraTypes.size();
        const int x     = 30;
        const int w     = SCREEN_W - 2 * x;
        const int h     = 70 + count * rowH + 96;
        const int top   = (SCREEN_H - h) / 2;
        epd.fillRoundRect(x - 10, top - 10, w + 20, h + 20, 18, WHITE_);
        for (int i = 0; i < 4; i++) epd.drawRoundRect(x + i, top + i, w - 2 * i, h - 2 * i, 14 - i, BLACK_);
        text("Choose frequency", SCREEN_W / 2, top + 38, &fonts::FreeSansBold18pt7b, lgfx::textdatum_t::middle_center);
        for (int i = 0; i < count; i++) {
            const LoraType& type    = Config.loraTypes[i];
            const int y             = top + 70 + i * rowH;
            const bool inUse        = i == loraIndex;
            const uint32_t color    = inUse ? WHITE_ : BLACK_;
            const bool blocked      = type.frequency < RADIO_MIN_FREQ || type.frequency > RADIO_MAX_FREQ;
            if (inUse) {
                epd.fillRoundRect(x + 14, y + 4, w - 28, rowH - 8, 10, BLACK_);
            } else {
                epd.drawRoundRect(x + 14, y + 4, w - 28, rowH - 8, 10, BLACK_);
            }
            text("F" + String(i + 1) + "   " + String(type.frequency / 1000000.0, 3) + " MHz", x + 34, y + 34, &fonts::FreeSansBold18pt7b, lgfx::textdatum_t::middle_left, color);
            text("SF" + String(type.spreadingFactor) + "   CR 4:" + String(type.codingRate4) + "   " + bandwidthLabel(type.signalBandwidth) + (blocked ? "   (no Tx)" : ""), x + 34, y + 72, &fonts::FreeSans12pt7b, lgfx::textdatum_t::middle_left, color);
            addButton(x, y, w, rowH, [i]() {
                loraIndex       = i;
                currentLoRaType = &Config.loraTypes[loraIndex];
                STATION_Utils::saveIndex(1, loraIndex);
                LoRa_Utils::applyLoRaType();
                go(SCREEN_CONFIG_LORA);
            });
        }
        button(x + 14, top + h - 86, w - 28, 72, "Cancel", []() { go(SCREEN_CONFIG_LORA); });
    }

    void drawConfigBattery() {
        header("Battery + telemetry", true, SCREEN_CONFIG);
        const int rowH = 100;
        int y = HEADER_H + 10;
        int mode = !Config.battery.sendVoltage ? 0 : (Config.battery.voltageAsTelemetry ? 2 : 1);
        static const char* modes[] = {"No", "In the comment", "As telemetry"};
        row(y, rowH, "Send voltage", modes[mode], [mode]() {
            openChoice("Send voltage", {"No", "In the comment", "As telemetry"}, mode, [](int index) {
                Config.battery.sendVoltage          = index != 0;
                Config.battery.voltageAsTelemetry   = index == 2;
                saveConfig();
                sendStartTelemetry = true;
            });
        });
        y += rowH;
        row(y, rowH, "Send in every beacon", onOff(Config.battery.sendVoltageAlways), []() { toggle(&Config.battery.sendVoltageAlways); });
        y += rowH;
        row(y, rowH, "Power off if low", onOff(Config.battery.monitorVoltage), []() {
            if (!Config.battery.monitorVoltage && T5S3_Board::batteryVoltage() < 1.5) {
                toast("No battery reading: not enabled");       // it would power off at once
                return;
            }
            toggle(&Config.battery.monitorVoltage);
        });
        y += rowH;
        row(y, rowH, "Low voltage", String(Config.battery.sleepVoltage, 2) + " V", []() {
            configText("Low voltage", "Volts (2.5 - 3.7)", String(Config.battery.sleepVoltage, 2), 4, EDITOR_NUMBER, false, [](const String& value) {
                float voltage = value.toFloat();
                if (voltage < 2.5 || voltage > 3.7) return false;
                Config.battery.sleepVoltage = voltage;
                return true;
            });
        });
        y += rowH;
        row(y, rowH, "Weather sensor (I2C)", onOff(Config.telemetry.active), []() {
            Config.telemetry.active = !Config.telemetry.active;
            saveConfig();
            drawScreen();
            toast("Restart the board to apply it");
        });
        y += rowH;
        row(y, rowH, "Send sensor data", onOff(Config.telemetry.sendTelemetry), []() {
            sendStartTelemetry = true;
            toggle(&Config.telemetry.sendTelemetry);
        });
        y += rowH;
        row(y, rowH, "Temperature correction", String(Config.telemetry.temperatureCorrection, 1) + " C", []() {
            configText("Temperature", "Correction in C (-5 to 5)", String(Config.telemetry.temperatureCorrection, 1), 4, EDITOR_NUMBER, false, [](const String& value) {
                float correction = value.toFloat();
                if (correction < -5 || correction > 5) return false;
                Config.telemetry.temperatureCorrection = correction;
                return true;
            });
        });
    }

    void drawConfigBluetooth() {
        header("Bluetooth", true, SCREEN_CONFIG);
        const int rowH = 110;
        int y = HEADER_H + 10;
        row(y, rowH, "Bluetooth (BLE)", onOff(bluetoothActive), []() {
            askConfirm("Bluetooth", bluetoothActive ? "Turn Bluetooth off and restart?" : "Turn Bluetooth on and restart? The board does not sleep while it is on.", []() {
                Config.bluetooth.active = !bluetoothActive;
                saveConfig();
                restart("Bluetooth changed");
            });
        });
        y += rowH;
        row(y, rowH, "Name", Config.bluetooth.deviceName, []() {
            configText("Bluetooth name", "Used from the next restart", Config.bluetooth.deviceName, 20, EDITOR_TEXT, false, [](const String& value) {
                Config.bluetooth.deviceName = value;
                return true;
            });
        });
        y += rowH;
        row(y, rowH, "Protocol", Config.bluetooth.useKISS ? "KISS" : "TNC2", []() {
            if (!bluetoothActive) {
                toggle(&Config.bluetooth.useKISS);
                return;
            }
            askConfirm("Protocol", "Change the protocol and restart?", []() {       // the BLE service depends on it
                Config.bluetooth.useKISS = !Config.bluetooth.useKISS;
                saveConfig();
                restart("Bluetooth changed");
            });
        });
        y += rowH;
        row(y, rowH, "Send GPS (NMEA)", onOff(Config.bluetooth.sendNMEA), []() { toggle(&Config.bluetooth.sendNMEA); });
    }

    void drawConfigMail() {
        header("Mail", true, SCREEN_CONFIG);
        const int rowH = 110;
        int y = HEADER_H + 10;
        row(y, rowH, "Email", Config.email, []() {
            configText("Email", "To send your GPS position", Config.email, 45, EDITOR_TEXT, true, [](const String& value) {
                Config.email = value;
                return true;
            });
        });
        y += rowH;
        row(y, rowH, "Winlink password", Config.winlink.password == "" ? "Not set" : "******", []() {
            configText("Winlink", "Password", "", 20, EDITOR_TEXT, false, [](const String& value) {
                Config.winlink.password = value;
                return true;
            });
        });
    }

    // ------------------------------------------------------------ stations

    void stationHeard(const APRSPacket& packet) {
        if (packet.header != "") return;            // 3rd party: an iGate sent it, the station itself was not heard (report services)
        HeardStation station = {};
        for (size_t i = 0; i < heardStations.size(); i++) {
            if (heardStations[i].packet.sender != packet.sender) continue;
            station = heardStations[i];
            heardStations.erase(heardStations.begin() + i);
            break;
        }
        station.packet  = packet;
        station.time    = millis();
        if ((packet.type == 0 || packet.type == 4) && (packet.latitude != 0 || packet.longitude != 0)) {    // GPS or Mic-E
            station.hasPosition = true;
            station.latitude    = packet.latitude;
            station.longitude   = packet.longitude;
            station.speed       = packet.speed;
            station.course      = packet.course;
            station.altitude    = packet.altitude;
            station.symbol      = packet.symbol;
            station.overlay     = packet.overlay;
            if (packet.payload != "") station.comment = packet.payload;     // trackers do not send it in every beacon
        } else if (packet.type == 2) {
            station.status = packet.payload;
        }
        heardStations.insert(heardStations.begin(), station);
        if (heardStations.size() > HEARD_STATIONS_MAX) heardStations.pop_back();
        heardCounter++;
    }

    String elapsed(uint32_t since) {
        uint32_t minutes = (millis() - since) / 60000;
        if (minutes == 0) return "now";
        if (minutes < 60) return String(minutes) + " min";
        if (minutes < 48 * 60) return String(minutes / 60) + " h";
        return String(minutes / (24 * 60)) + " d";
    }

    String heardAgo(const HeardStation& station) {
        return elapsed(station.time);
    }

    bool distanceKnown(const HeardStation& station) {       // without our own position the distance makes no sense
        return station.hasPosition && gps.location.isValid();
    }

    String distanceTo(const HeardStation& station) {
        if (!distanceKnown(station)) return "---";
        double meters = TinyGPSPlus::distanceBetween(gps.location.lat(), gps.location.lng(), station.latitude, station.longitude);
        if (meters < 1000) return String(meters, 0) + " m";
        return String(meters / 1000.0, meters < 100000 ? 1 : 0) + " km";
    }

    String courseTo(const HeardStation& station) {
        if (!distanceKnown(station)) return "---";
        double course = TinyGPSPlus::courseTo(gps.location.lat(), gps.location.lng(), station.latitude, station.longitude);
        return String(course, 0) + " " + TinyGPSPlus::cardinal(course);
    }

    String packetType(const APRSPacket& packet) {
        switch (packet.type) {
            case 0:     return "Position";
            case 1:     return "Message to " + packet.addressee;
            case 2:     return "Status";
            case 3:     return "Telemetry";
            case 4:     return String("Mic-E: ") + miceName(packet.miceType);
            case 5:     return "Object";
            default:    return "Other";
        }
    }

    void drawStations() {
        header("Heard Stations", true, stationsBackScreen);
        if (heardStations.empty()) {
            text("No stations heard yet", SCREEN_W / 2, SCREEN_H / 2, &fonts::FreeSansBold18pt7b, lgfx::textdatum_t::middle_center);
            return;
        }
        const int distanceX = 320;          // right side of the distance
        const int courseX   = 332;
        const int rowH      = 86;
        const int y0        = HEADER_H + 34;
        text("Station", MARGIN, HEADER_H + 18, &fonts::FreeSans9pt7b);
        text("Distance", distanceX, HEADER_H + 18, &fonts::FreeSans9pt7b, lgfx::textdatum_t::middle_right);
        text("Course", courseX, HEADER_H + 18, &fonts::FreeSans9pt7b);
        text("Heard", SCREEN_W - MARGIN, HEADER_H + 18, &fonts::FreeSans9pt7b, lgfx::textdatum_t::middle_right);
        epd.drawFastHLine(MARGIN, y0 - 1, SCREEN_W - 2 * MARGIN, BLACK_);
        for (size_t i = 0; i < heardStations.size(); i++) {
            const HeardStation& station = heardStations[i];
            const int y = y0 + i * rowH;
            text(fitText(station.packet.sender, 195, &fonts::FreeSansBold12pt7b), MARGIN, y + rowH / 2, &fonts::FreeSansBold12pt7b);
            text(distanceTo(station), distanceX, y + rowH / 2, &fonts::FreeSans12pt7b, lgfx::textdatum_t::middle_right);
            text(courseTo(station), courseX, y + rowH / 2, &fonts::FreeSans12pt7b);
            text(heardAgo(station), SCREEN_W - MARGIN, y + rowH / 2, &fonts::FreeSans9pt7b, lgfx::textdatum_t::middle_right);
            epd.drawFastHLine(MARGIN, y + rowH - 1, SCREEN_W - 2 * MARGIN, BLACK_);
            const String callsign = station.packet.sender;      // the order changes with each packet
            addButton(0, y, SCREEN_W, rowH, [callsign]() {
                selectedStation = callsign;
                go(SCREEN_STATION);
            });
        }
    }

    void drawStationSymbol(const HeardStation& station, int y, int rowH) {
        int index = -1;                             // the drawings are only of the primary table ("/")
        if (station.overlay == "/") {
            for (int i = 0; i < symbolArraySize; i++) if (station.symbol == symbolArray[i]) index = i;
        }
        if (index == -1) {                          // no drawing: table (or overlay) + symbol, as in the packet
            row(y, rowH, "Symbol", station.symbol == "" ? String("---") : station.overlay + station.symbol, nullptr);
            return;
        }
        row(y, rowH, "Symbol", "", nullptr);
        drawBitmap(symbolsAPRS[index], SCREEN_W - MARGIN - 8 - 48, y + (rowH - 42) / 2, 3);
        text(station.overlay + station.symbol, SCREEN_W - MARGIN - 8 - 64, y + rowH / 2, &fonts::FreeSans12pt7b, lgfx::textdatum_t::middle_right);
    }

    void drawStation() {
        header(selectedStation, true, SCREEN_STATIONS);
        const HeardStation* found = nullptr;
        for (const HeardStation& station : heardStations) if (station.packet.sender == selectedStation) found = &station;
        if (found == nullptr) {
            text("No longer in the last " + String(HEARD_STATIONS_MAX), SCREEN_W / 2, SCREEN_H / 2, &fonts::FreeSansBold12pt7b, lgfx::textdatum_t::middle_center);
            return;
        }
        const HeardStation& station = *found;
        const int rowH = 56;
        int y = HEADER_H + 8;
        const String ago = heardAgo(station);
        row(y, rowH, "Heard", ago == "now" ? ago : ago + " ago", nullptr);
        drawStationSymbol(station, y += rowH, rowH);
        row(y += rowH, rowH, "Distance", distanceTo(station), nullptr);
        row(y += rowH, rowH, "Course to it", courseTo(station), nullptr);
        row(y += rowH, rowH, "Position", station.hasPosition ? String(station.latitude, 4) + "  " + String(station.longitude, 4) : String("---"), nullptr);
        row(y += rowH, rowH, "Moving", station.speed > 0 ? String(station.speed) + " km/h   " + String(station.course) + " " + TinyGPSPlus::cardinal(station.course) : String("---"), nullptr);
        row(y += rowH, rowH, "Altitude", station.altitude != 0 ? String(station.altitude) + " m" : String("---"), nullptr);
        row(y += rowH, rowH, "Signal", String(station.packet.rssi) + " dBm   SNR " + String(station.packet.snr, 1), nullptr);
        row(y += rowH, rowH, "Path", station.packet.path == "" ? String("Direct") : station.packet.path, nullptr);
        row(y += rowH, rowH, "Last packet", packetType(station.packet), nullptr);
        y += rowH + 16;
        if (station.comment != "") {
            text("Comment", MARGIN + 8, y + 10, &fonts::FreeSans9pt7b);
            y = wrappedText(station.comment, MARGIN + 8, y + 24, SCREEN_W - 2 * MARGIN - 16, 32, 3, &fonts::FreeSans12pt7b) + 10;
        }
        if (station.status != "") {
            text("Status", MARGIN + 8, y + 10, &fonts::FreeSans9pt7b);
            wrappedText(station.status, MARGIN + 8, y + 24, SCREEN_W - 2 * MARGIN - 16, 32, 2, &fonts::FreeSans12pt7b);
        }
        const String callsign = selectedStation;
        button(MARGIN, 864, SCREEN_W - 2 * MARGIN, 76, "Send message", [callsign]() {
            if (callsignMissing()) {
                toast("Set your callsign first: APRS > Menu > Configuration");
            } else {
                sendMessageTo(callsign, SCREEN_STATION);
            }
        }, true);
    }

    // ------------------------------------------------------------ reports

    bool botBusy() {
        return !botAnswered && millis() - botRequestTime < REPORT_WAIT_TIME;
    }

    void botRequested(uint8_t type) {
        botRequest      = type;
        botRequestTime  = millis();
        botAnswered     = false;
    }

    void weatherReceived(const String& place, const String& summary, const String& temperature, const String& pressure, const String& humidity, const String& wind) {
        Report& report      = reports[REPORT_WEATHER];
        report.waiting      = false;
        report.answerTime   = millis();
        report.lines        = {place, summary, "Temperature: " + temperature, "Pressure: " + pressure, "Humidity: " + humidity, "Wind: " + wind};
        reportCounter++;
        if (screen != SCREEN_REPORTS && screen != SCREEN_REPORT) toast("Weather report received");
        MSG_Utils::saveNewMessage(0, report.service, "WX " + place + ": " + summary + ", " + temperature + ", " + pressure + ", " + humidity + ", wind " + wind);
    }

    void messageReceived(const String& sender, const String& message) {
        if (sender != "9M2PJU-4" || botRequest == REPORT_NONE || millis() - botRequestTime > REPORT_LATE_TIME) return;
        bool firstPart = !botAnswered;
        botAnswered = true;
        if (botRequest >= REPORT_COUNT) return;         // answer to the email request: only a message
        Report& report = reports[botRequest];
        if (firstPart) report.lines.clear();
        for (const String& line : report.lines) if (line == message) return;        // repeated
        if (report.lines.size() < 6) report.lines.push_back(message);               // long answers come in more than one message
        report.waiting      = false;
        report.answerTime   = millis();
        reportCounter++;
    }

    String reportState(const Report& report) {
        if (report.waiting) return millis() - report.requestTime < REPORT_WAIT_TIME ? "Waiting..." : "No answer";
        if (report.lines.empty()) return "";
        String ago = elapsed(report.answerTime);
        return ago == "now" ? ago : ago + " ago";
    }

    void requestReport() {
        Report& report = reports[selectedReport];
        if (callsignMissing()) {
            toast("Set your callsign first: APRS > Menu > Configuration");
            return;
        }
        if (report.waiting && millis() - report.requestTime < REPORT_WAIT_TIME) {
            toast("Already requested, waiting for the answer");
            return;
        }
        if (selectedReport != REPORT_WEATHER) {
            if (botBusy()) {
                toast("Wait for the previous answer from 9M2PJU-4");
                return;
            }
            botRequested(selectedReport);
        }
        report.waiting      = true;
        report.requestTime  = millis();
        MSG_Utils::addToOutputBuffer(0, report.service, report.query);
        drawScreen();
    }

    void drawReports() {
        header("Reports", true, SCREEN_APRS_MENU);
        const int rowH = 110;
        for (int i = 0; i < REPORT_COUNT; i++) {
            row(HEADER_H + 10 + i * rowH, rowH, reports[i].name, reportState(reports[i]), [i]() {
                selectedReport = i;
                go(SCREEN_REPORT);
            });
        }
        wrappedText("Answers come back only if an iGate near you also transmits to LoRa. They are saved in Messages too.", MARGIN + 8, 540, SCREEN_W - 2 * MARGIN - 16, 34, 4, &fonts::FreeSans12pt7b);
    }

    void drawReport() {
        const Report& report = reports[selectedReport];
        header(report.name, true, SCREEN_REPORTS);
        const int rowH = 70;
        row(HEADER_H + 8, rowH, "Asked to", report.service, nullptr);
        row(HEADER_H + 8 + rowH, rowH, "State", report.waiting || !report.lines.empty() ? reportState(report) : String("Not requested yet"), nullptr);
        int y = 225;
        if (report.waiting && !report.lines.empty()) {
            text("Previous answer, " + elapsed(report.answerTime), MARGIN + 8, y, &fonts::FreeSans12pt7b);
            y += 35;
        }
        for (const String& line : report.lines) y = wrappedText(line, MARGIN + 8, y, SCREEN_W - 2 * MARGIN - 16, 44, 4, &fonts::FreeSans18pt7b) + 14;
        epd.fillRect(0, 780, SCREEN_W, SCREEN_H - 780, WHITE_);     // very long answers are complete in Messages
        text("Position used: your last beacon heard by an iGate", SCREEN_W / 2, 820, &fonts::FreeSans9pt7b, lgfx::textdatum_t::middle_center);
        button(MARGIN, 864, SCREEN_W - 2 * MARGIN, 76, "Request", requestReport, true);
    }

    // ------------------------------------------------------------ winlink

    bool winlinkScreen() {
        return screen >= SCREEN_WINLINK && screen <= SCREEN_WL_ALIAS;
    }

    void winlinkCommand(const String& command) {
        String cleaned = command;
        cleaned.replace("{", "(");              // "{" starts the ack number
        MSG_Utils::addToOutputBuffer(1, "WLNK-1", cleaned);
    }

    void loadSavedMails() {
        loadedWLNKMails.clear();
        if (MSG_Utils::getNumWLNKMails() > 0) MSG_Utils::loadMessagesFromMemory(1);
    }

    void closeWinlinkSession() {            // only here: nothing is sent
        MSG_Utils::cancelMessagesTo("WLNK-1");
        lastChallengeTime   = 0;            // if not, the next login would repeat the old answer
        winlinkStatus       = 0;
    }

    void startWinlinkLogin() {
        if (callsignMissing()) {
            toast("Set your callsign first: APRS > Menu > Configuration");
            return;
        }
        const String& password = Config.winlink.password;
        if (password == "" || password == "NOPASS" || password == "ABCDEF") {       // default values
            toast("Set your Winlink password first: Configuration > Mail");
            return;
        }
        closeWinlinkSession();
        WINLINK_Utils::login();
        go(SCREEN_WL_LOGIN);
    }

    void drawPending(int y) {
        int pending = MSG_Utils::getPendingMessagesTo("WLNK-1");
        if (pending > 0) text("Waiting for WLNK-1: " + String(pending) + (pending == 1 ? " message" : " messages"), SCREEN_W / 2, y, &fonts::FreeSansBold12pt7b, lgfx::textdatum_t::middle_center);
    }

    void openSavedMails() {
        if (MSG_Utils::getNumWLNKMails() == 0) {
            toast("No mails saved");
            return;
        }
        savedMailPage = 0;
        go(SCREEN_WL_SAVED);
    }

    void drawWinlink() {
        header("Winlink", true, SCREEN_APRS_MENU);
        const int rowH = 110;
        int y = HEADER_H + 10;
        if (winlinkStatus == 5) {
            row(y, rowH, "Mailbox", "Session open", []() { go(SCREEN_WL_MAILBOX); });
        } else if (winlinkStatus != 0) {
            row(y, rowH, "Login", "In progress", []() { go(SCREEN_WL_LOGIN); });
        } else {
            row(y, rowH, "Login", "", startWinlinkLogin);
        }
        row(y += rowH, rowH, "Saved mails", String(MSG_Utils::getNumWLNKMails()), openSavedMails);
        row(y += rowH, rowH, "Delete saved mails", "", []() {
            if (MSG_Utils::getNumWLNKMails() == 0) {
                toast("No mails saved");
                return;
            }
            askConfirm("Delete", "Delete all the mails saved in this board?", []() {
                MSG_Utils::deleteFile(1);
                MSG_Utils::clearWLNKMails();
                knownMails          = 0;
                lastArrivalIsMail   = false;
                go(SCREEN_WINLINK);
            });
        });
        row(y += rowH, rowH, "\"winlink\" as comment", onOff(winlinkCommentState), []() {
            winlinkCommentState = !winlinkCommentState;
            drawScreen();
        });
        if (winlinkStatus == 5) {
            row(y += rowH, rowH, "Forget session", "without log out", []() {
                askConfirm("Winlink", "Close the session only in this board? Use it if WLNK-1 does not answer.", []() {
                    closeWinlinkSession();
                    go(SCREEN_WINLINK);
                });
            });
        }
        if (winlinkStatus != 0) wrappedText("Smart Beacon is paused while the session is open.", MARGIN + 8, y + rowH + 24, SCREEN_W - 2 * MARGIN - 16, 34, 3, &fonts::FreeSans12pt7b);
    }

    void drawWinlinkLogin() {
        static const char* steps[] = {"Contacting WLNK-1", "Waiting for the challenge", "Challenge answered", "Checking the answer"};
        header("Winlink login", true, SCREEN_WINLINK);
        if (winlinkStatus == 0) {
            text("No answer from WLNK-1", SCREEN_W / 2, 300, &fonts::FreeSansBold18pt7b, lgfx::textdatum_t::middle_center);
            wrappedText("An iGate near you has to hear you and also transmit the answers to LoRa.", MARGIN + 8, 360, SCREEN_W - 2 * MARGIN - 16, 34, 4, &fonts::FreeSans12pt7b);
            button(MARGIN, 864, SCREEN_W - 2 * MARGIN, 76, "Try again", startWinlinkLogin, true);
            return;
        }
        for (int i = 0; i < 4; i++) {
            const int y     = 180 + i * 90;
            const bool done = winlinkStatus > i + 1;
            if (done) {
                epd.fillCircle(50, y, 14, BLACK_);
            } else {
                epd.drawCircle(50, y, 14, BLACK_);
                if (winlinkStatus == i + 1) epd.fillCircle(50, y, 6, BLACK_);
            }
            text(steps[i], 90, y, winlinkStatus == i + 1 ? &fonts::FreeSansBold12pt7b : &fonts::FreeSans12pt7b);
        }
        text("It can take some minutes", SCREEN_W / 2, 580, &fonts::FreeSans12pt7b, lgfx::textdatum_t::middle_center);
        button(MARGIN, 864, SCREEN_W - 2 * MARGIN, 76, "Cancel", []() {
            closeWinlinkSession();
            go(SCREEN_WINLINK);
        });
    }

    void writeMailLine() {
        String title = mail.replyTo > 0 ? "Reply to mail " + String(mail.replyTo) : String("Write mail");
        openEditor({title, "Line " + String(mail.lines.size() + 1), "", APRS_MSG_MAX, EDITOR_TEXT, false, "Add", mail.lines.empty() ? SCREEN_WL_MAILBOX : SCREEN_WL_COMPOSE, [](const String& value) {
            for (const String& line : mail.lines) {
                if (line == value) {                    // the output buffer discards repeated texts
                    toast("That line is already in the mail");
                    return;
                }
            }
            mail.lines.push_back(value);
            go(SCREEN_WL_COMPOSE);
        }});
    }

    bool validAddress(const String& value) {
        for (size_t i = 0; i < value.length(); i++) {
            char c = value[i];
            if (!isalnum(c) && c != '-' && c != '.' && c != '@' && c != '_') return false;
        }
        return value.length() > 0;
    }

    void writeMail() {
        mail = {0, "", "", {}};
        openEditor({"Write mail", "To (callsign or email)", "", 40, EDITOR_TEXT, false, "Next", SCREEN_WL_MAILBOX, [](const String& addressee) {
            if (!validAddress(addressee)) {
                toast("Address not valid");
                return;
            }
            mail.addressee = addressee;
            size_t maxSubject = APRS_MSG_MAX - 4 - addressee.length();       // "SP addressee subject" goes in one message
            openEditor({"Write mail", "Subject", "", maxSubject, EDITOR_TEXT, false, "Next", SCREEN_WL_MAILBOX, [](const String& subject) {
                mail.subject = subject;
                writeMailLine();
            }});
        }});
    }

    void drawCompose() {
        header(mail.replyTo > 0 ? "Reply to mail " + String(mail.replyTo) : String("Write mail"), true, SCREEN_WL_MAILBOX);
        int y = HEADER_H + 20;
        if (mail.replyTo == 0) {
            text("To", MARGIN, y + 14, &fonts::FreeSans12pt7b);
            text(fitText(mail.addressee, SCREEN_W - 2 * MARGIN - 100, &fonts::FreeSansBold12pt7b), 120, y + 14, &fonts::FreeSansBold12pt7b);
            text("Subject", MARGIN, y + 54, &fonts::FreeSans12pt7b);
            text(fitText(mail.subject, SCREEN_W - 2 * MARGIN - 100, &fonts::FreeSansBold12pt7b), 120, y + 54, &fonts::FreeSansBold12pt7b);
            y += 84;
        }
        epd.drawFastHLine(MARGIN, y, SCREEN_W - 2 * MARGIN, BLACK_);
        y += 16;
        for (const String& line : mail.lines) y = wrappedText(line, MARGIN, y, SCREEN_W - 2 * MARGIN, 34, 3, &fonts::FreeSans12pt7b) + 6;
        if (mail.lines.size() < 5) button(MARGIN, 772, 240, 76, "Add line", writeMailLine);
        button(SCREEN_W - MARGIN - 240, 772, 240, 76, "Discard", []() {
            mail = {0, "", "", {}};
            go(SCREEN_WL_MAILBOX);
        });
        button(MARGIN, 864, SCREEN_W - 2 * MARGIN, 76, "Send mail", []() {
            if (winlinkStatus != 5) {
                toast("The session is not open");
                return;
            }
            winlinkCommand(mail.replyTo > 0 ? "Y" + String(mail.replyTo) : "SP " + mail.addressee + " " + mail.subject);
            for (const String& line : mail.lines) winlinkCommand(line);
            winlinkCommand("/EX");
            mail = {0, "", "", {}};
            go(SCREEN_WL_MAILBOX);
        }, true);
    }

    void drawMailbox() {
        header("Winlink mailbox", true, SCREEN_WINLINK);
        const int rowH = 100;
        int y = HEADER_H + 10;
        row(y, rowH, "List pending mails", "", []() { winlinkCommand("L"); drawScreen(); });
        row(y += rowH, rowH, "Mail by number", "read, reply...", []() {
            openEditor({"Mail by number", "Number in the pending list", "", 3, EDITOR_NUMBER, false, "Open", SCREEN_WL_MAILBOX, [](const String& value) {
                int number = value.toInt();
                if (number < 1) {
                    toast("Number not valid");
                    return;
                }
                mailNumber = number;
                go(SCREEN_WL_MAIL);
            }});
        });
        row(y += rowH, rowH, "Write mail", "", writeMail);
        row(y += rowH, rowH, "Received", String(MSG_Utils::getNumWLNKMails()), openSavedMails);
        row(y += rowH, rowH, "Alias", "", []() { go(SCREEN_WL_ALIAS); });
        row(y += rowH, rowH, "Log out", "", []() { winlinkCommand("B"); go(SCREEN_WINLINK); });
        drawPending(y + rowH + 40);
        wrappedText("The answers are saved in Received.", MARGIN + 8, y + rowH + 80, SCREEN_W - 2 * MARGIN - 16, 34, 2, &fonts::FreeSans12pt7b);
    }

    void drawServerMail() {
        header("Mail " + String(mailNumber), true, SCREEN_WL_MAILBOX);
        const int rowH = 110;
        int y = HEADER_H + 10;
        row(y, rowH, "Read", "", []() { winlinkCommand("R" + String(mailNumber)); go(SCREEN_WL_MAILBOX); });
        row(y += rowH, rowH, "Reply", "", []() {
            mail = {mailNumber, "", "", {}};
            writeMailLine();
        });
        row(y += rowH, rowH, "Forward", "", []() {
            openEditor({"Forward mail " + String(mailNumber), "To (callsign or email)", "", 40, EDITOR_TEXT, false, "Send", SCREEN_WL_MAIL, [](const String& addressee) {
                if (!validAddress(addressee)) {
                    toast("Address not valid");
                    return;
                }
                winlinkCommand("F" + String(mailNumber) + " " + addressee);
                go(SCREEN_WL_MAILBOX);
            }});
        });
        row(y += rowH, rowH, "Delete", "", []() {
            askConfirm("Delete", "Delete mail " + String(mailNumber) + " from the Winlink server?", []() {
                winlinkCommand("K" + String(mailNumber));
                go(SCREEN_WL_MAILBOX);
            });
        });
    }

    void drawSavedMails() {
        header("Saved mails", true, winlinkStatus == 5 ? SCREEN_WL_MAILBOX : SCREEN_WINLINK);
        loadSavedMails();
        const int rowH  = 104;
        int total       = loadedWLNKMails.size();
        int pages       = max(1, (total + MESSAGES_PER_PAGE - 1) / MESSAGES_PER_PAGE);
        savedMailPage   = constrain(savedMailPage, 0, pages - 1);
        for (int i = 0; i < MESSAGES_PER_PAGE; i++) {
            int index = total - 1 - (savedMailPage * MESSAGES_PER_PAGE + i);        // newest first
            if (index < 0) break;
            int y = HEADER_H + 8 + i * rowH;
            wrappedText(loadedWLNKMails[index], MARGIN + 8, y + 18, SCREEN_W - 2 * MARGIN - 16, 36, 2, &fonts::FreeSans12pt7b);
            epd.drawFastHLine(MARGIN, y + rowH - 1, SCREEN_W - 2 * MARGIN, BLACK_);
            addButton(0, y, SCREEN_W, rowH, [index]() {
                savedMailIndex = index;
                go(SCREEN_WL_SAVED_MAIL);
            });
        }
        if (pages > 1) {
            if (savedMailPage > 0) button(MARGIN, 866, 150, 76, "Newer", []() { savedMailPage--; drawScreen(); });
            text(String(savedMailPage + 1) + " / " + String(pages), SCREEN_W / 2, 904, &fonts::FreeSans12pt7b, lgfx::textdatum_t::middle_center);
            if (savedMailPage < pages - 1) button(SCREEN_W - MARGIN - 150, 866, 150, 76, "Older", []() { savedMailPage++; drawScreen(); });
        }
    }

    void drawSavedMail() {
        header("Saved mail", true, SCREEN_WL_SAVED);
        if (savedMailIndex < 0 || savedMailIndex >= (int)loadedWLNKMails.size()) return;
        String body = loadedWLNKMails[savedMailIndex];
        body.trim();
        wrappedText(body, MARGIN, 90, SCREEN_W - 2 * MARGIN, 48, 14, &fonts::FreeSans18pt7b);
        // one mail can come in several messages: previous / next in the order they arrived
        if (savedMailIndex > 0) button(MARGIN, 864, 240, 76, "Previous", []() { savedMailIndex--; drawScreen(); });
        if (savedMailIndex < (int)loadedWLNKMails.size() - 1) button(SCREEN_W - MARGIN - 240, 864, 240, 76, "Next", []() { savedMailIndex++; drawScreen(); });
    }

    void drawAlias() {
        header("Winlink alias", true, SCREEN_WL_MAILBOX);
        const int rowH = 110;
        int y = HEADER_H + 10;
        row(y, rowH, "Create alias", "", []() {
            openEditor({"Create alias", "Alias (short name)", "", 12, EDITOR_TEXT, false, "Next", SCREEN_WL_ALIAS, [](const String& alias) {
                if (!validAddress(alias)) {
                    toast("Alias not valid");
                    return;
                }
                openEditor({"Alias " + alias, "Complete address", "", 45, EDITOR_TEXT, false, "Create", SCREEN_WL_ALIAS, [alias](const String& address) {
                    if (!validAddress(address)) {
                        toast("Address not valid");
                        return;
                    }
                    winlinkCommand("A " + alias + "=" + address);
                    go(SCREEN_WL_ALIAS);
                }});
            }});
        });
        row(y += rowH, rowH, "Delete alias", "", []() {
            openEditor({"Delete alias", "Alias to delete", "", 12, EDITOR_TEXT, false, "Delete", SCREEN_WL_ALIAS, [](const String& alias) {
                if (!validAddress(alias)) {
                    toast("Alias not valid");
                    return;
                }
                winlinkCommand("A " + alias + "=");
                go(SCREEN_WL_ALIAS);
            }});
        });
        row(y += rowH, rowH, "List all alias", "", []() { winlinkCommand("AL"); drawScreen(); });
        drawPending(y + rowH + 40);
    }

    // ------------------------------------------------------------ extras

    void sendEmailWithGPS() {
        if (callsignMissing()) {
            toast("Set your callsign first: APRS > Menu > Configuration");
        } else if (Config.email == "") {
            toast("Set your email first: Configuration > Mail");
        } else if (botBusy()) {
            toast("Wait for the previous answer from 9M2PJU-4");
        } else {
            botRequested(REPORT_EMAIL);
            MSG_Utils::addToOutputBuffer(0, "9M2PJU-4", "posmsg " + Config.email);
            toast("Requesting email to " + Config.email);
        }
    }

    bool readyForBeacon() {
        if (callsignMissing()) {
            toast("Set your callsign first: APRS > Menu > Configuration");
        } else if (disableGPS) {
            toast("GPS is off: no position to send");
        } else if (!gps.location.isValid()) {
            toast("No GPS position yet");
        } else {
            return true;
        }
        return false;
    }

    void beaconWithComment() {
        if (!readyForBeacon()) return;
        openEditor({"Beacon + comment", "Comment for this beacon only", "", APRS_MSG_MAX, EDITOR_TEXT, false, "Send", SCREEN_EXTRAS, [](const String& value) {
            if (!readyForBeacon()) return;
            String packet = APRSPacketLib::generateBase91GPSBeaconPacket(currentBeacon->callsign, "APLRT1", Config.path, currentBeacon->overlay, APRSPacketLib::encodeGPSIntoBase91(gps.location.lat(), gps.location.lng(), gps.course.deg(), gps.speed.knots(), currentBeacon->symbol, Config.sendAltitude, gps.altitude.feet(), sendStandingUpdate, currentBeacon->ambiguityLevel));
            packet += value;
            go(SCREEN_EXTRAS);
            displayShow("<<< TX >>>", "", packet, 100);
            LoRa_Utils::sendNewPacket(packet);
        }});
    }

    void drawExtras() {                     // no flashlight: this board has no led for it
        header("Extras", true, SCREEN_APRS_MENU);
        const int rowH = 110;
        int y = HEADER_H + 10;
        row(y, rowH, "Send Email (GPS)", "", sendEmailWithGPS);
        row(y + rowH, rowH, "Digipeater", onOff(digipeaterActive), []() {
            digipeaterActive = !digipeaterActive;
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "Main", "%s", digipeaterActive ? "Digipeater ON" : "Digipeater OFF");
            drawScreen();
        });
        row(y + 2 * rowH, rowH, "S.O.S.", onOff(sosActive), []() {
            sosActive = !sosActive;         // same as the other boards: only the state changes
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "Main", "S.O.S Mode %s", sosActive ? "ON" : "OFF");
            drawScreen();
            if (sosActive) toast("S.O.S. does not transmit anything yet");
        });
        row(y + 3 * rowH, rowH, "Beacon (GPS) + Comment", "", beaconWithComment);
    }

    // ------------------------------------------------------------ navigation

    String getLiveData() {          // the screen is only refreshed if some of this changes
        const time_t timeNow = now();
        String data = Utils::createTimeString(timeNow).substring(0, 5) + batteryLabel();
        if (screen == SCREEN_APRS) {
            data += MSG_Utils::getLastHeardTracker() + String(MSG_Utils::getNumAPRSMessages()) + "," + String((millis() - lastTxTime) / 60000) + String(gps.satellites.value()) + "," + String(winlinkStatus);
            if (gps.location.isValid()) {
                data += String(gps.location.lat(), 4) + String(gps.location.lng(), 4);
                data += String(gps.speed.kmph(), 0) + "," + String(gps.altitude.meters() / 10, 0);
            }
        }
        if (screen == SCREEN_STATIONS || screen == SCREEN_STATION) {
            data = String(heardCounter);
            for (const HeardStation& station : heardStations) data += "," + heardAgo(station);
        } else if (screen == SCREEN_REPORTS || screen == SCREEN_REPORT) {
            data = String(reportCounter);
            for (const Report& report : reports) data += "," + reportState(report);
        } else if (winlinkScreen()) {
            data = String(winlinkStatus) + "," + String(MSG_Utils::getNumWLNKMails()) + "," + String(MSG_Utils::getPendingMessagesTo("WLNK-1"));
        }
        return data;
    }

    void drawScreen(bool clean) {
        buttons.clear();
        toastVisible = false;
        // full clean from time to time removes the ghosting left by the fast modes
        if (++drawsSinceClean >= 12) clean = true;
        if (clean) drawsSinceClean = 0;
        bool typing = screen == SCREEN_EDITOR && drawnScreen == SCREEN_EDITOR && !clean;
        drawnScreen = screen;
        beginDraw(clean ? epd_mode_t::epd_quality : (typing ? epd_mode_t::epd_fast : epd_mode_t::epd_text));
        epd.fillScreen(WHITE_);
        switch (screen) {
            case SCREEN_LAUNCHER:       drawLauncher(); break;
            case SCREEN_SETTINGS:       drawSettings(); break;
            case SCREEN_APP2:           drawPlaceholder("App 2"); break;
            case SCREEN_APP3:           drawPlaceholder("App 3"); break;
            case SCREEN_APP4:           drawPlaceholder("App 4"); break;
            case SCREEN_APRS:           drawAprs(); break;
            case SCREEN_APRS_MENU:      drawAprsMenu(); break;
            case SCREEN_MESSAGES:       drawMessages(); break;
            case SCREEN_MESSAGE_LIST:   drawMessageList(); break;
            case SCREEN_MESSAGE:        drawMessage(); break;
            case SCREEN_THURSDAY:       drawThursday(); break;
            case SCREEN_EDITOR:         drawEditor(); break;
            case SCREEN_CONFIRM:        drawConfirm(); break;
            case SCREEN_CHOICE:             drawChoice(); break;
            case SCREEN_CONFIG:             drawConfig(); break;
            case SCREEN_CONFIG_STATION:     drawConfigStation(); break;
            case SCREEN_CONFIG_SYMBOL:      drawConfigSymbol(); break;
            case SCREEN_CONFIG_BEACON:      drawConfigBeacon(); break;
            case SCREEN_CONFIG_LORA:        drawConfigLoRa(); break;
            case SCREEN_FREQUENCY:          drawFrequencyBox(); break;
            case SCREEN_CONFIG_BATTERY:     drawConfigBattery(); break;
            case SCREEN_CONFIG_BLUETOOTH:   drawConfigBluetooth(); break;
            case SCREEN_CONFIG_MAIL:        drawConfigMail(); break;
            case SCREEN_EXTRAS:             drawExtras(); break;
            case SCREEN_WINLINK:            drawWinlink(); break;
            case SCREEN_WL_LOGIN:           drawWinlinkLogin(); break;
            case SCREEN_WL_MAILBOX:         drawMailbox(); break;
            case SCREEN_WL_MAIL:            drawServerMail(); break;
            case SCREEN_WL_COMPOSE:         drawCompose(); break;
            case SCREEN_WL_SAVED:           drawSavedMails(); break;
            case SCREEN_WL_SAVED_MAIL:      drawSavedMail(); break;
            case SCREEN_WL_ALIAS:           drawAlias(); break;
            case SCREEN_REPORTS:            drawReports(); break;
            case SCREEN_REPORT:             drawReport(); break;
            case SCREEN_STATIONS:           drawStations(); break;
            case SCREEN_STATION:            drawStation(); break;
        }
        present();
        liveData = getLiveData();
    }

    void go(Screen newScreen) {
        screen = newScreen;
        drawScreen();
    }

    void updateLive() {
        const bool fullRedraw = screen == SCREEN_STATIONS || screen == SCREEN_STATION || screen == SCREEN_REPORTS || screen == SCREEN_REPORT || winlinkScreen();
        if (screen != SCREEN_LAUNCHER && screen != SCREEN_APRS && !fullRedraw) return;
        if (toastVisible || millis() - lastLiveCheck < 5000) return;
        lastLiveCheck = millis();
        String data = getLiveData();
        if (data == liveData) return;
        if (fullRedraw) {
            if (screen == SCREEN_WL_LOGIN && winlinkStatus == 5) screen = SCREEN_WL_MAILBOX;
            drawScreen();
            return;
        }
        liveData = data;
        beginDraw(epd_mode_t::epd_fast);
        drawBattery();
        if (screen == SCREEN_LAUNCHER) {
            drawLauncherLive();
        } else {
            drawAprsLive();
        }
        present();
    }

    // ------------------------------------------------------------ input

    // returns true on a new touch. All the actions run when the finger lands, not when it leaves
    bool newTouch(TouchState &touch) {
        if (!T5S3_Board::readTouch(touch)) {
            if (millis() - touchLastSeen > 400) {
                touchDown   = false;
                homeHeld    = false;
            }
            return false;
        }
        touchLastSeen = millis();
        if (touch.home && !homeHeld) {
            homeHeld = true;
            return true;
        }
        homeHeld = touch.home;
        if (!touch.pressed) {
            touchDown = false;
            return false;
        }
        if (touchDown) return false;
        touchDown = true;
        return true;
    }

    // 0 = nothing, 1 = BOOT (sleep / wake up), 2 = side button (home)
    uint8_t newButton() {
        bool boot   = T5S3_Board::bootButtonPressed();
        bool side   = T5S3_Board::sideButtonPressed();
        if (!boot && !side) {
            buttonsHeld = false;
            return 0;
        }
        if (buttonsHeld) return 0;
        buttonsHeld = true;
        return boot ? 1 : 2;
    }

    void press(int x, int y) {
        for (size_t i = 0; i < buttons.size(); i++) {
            const Button& b = buttons[i];
            if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) {
                auto action = b.action;             // the action redraws and clears this list
                action();
                return;
            }
        }
    }

    // ------------------------------------------------------------ sleep

    void drawStationTitle() {               // same place and fonts in the boot and sleep screens
        text("LoRa APRS Tracker", SCREEN_W / 2, 150, &fonts::FreeSansBold18pt7b, lgfx::textdatum_t::middle_center);
        if (callsignMissing()) {
            text("NO CALLSIGN", SCREEN_W / 2, 240, &fonts::FreeSansBold24pt7b, lgfx::textdatum_t::middle_center);
        } else {
            epd.setTextSize(1.5);
            text(currentBeacon->callsign, SCREEN_W / 2, 240, &fonts::FreeSansBold24pt7b, lgfx::textdatum_t::middle_center);
            epd.setTextSize(1);
        }
    }

    void drawSleepScreen() {
        beginDraw(epd_mode_t::epd_quality);
        epd.fillScreen(WHITE_);
        drawStationTitle();
        text("Sleeping - LoRa is listening", SCREEN_W / 2, 320, &fonts::FreeSans12pt7b, lgfx::textdatum_t::middle_center);
        int messages = MSG_Utils::getNumAPRSMessages();
        if (lastArrivalIsMail && loadedWLNKMails.size() > 0) {
            text("Last Winlink mail (" + String(MSG_Utils::getNumWLNKMails()) + " saved)", MARGIN, 440, &fonts::FreeSans12pt7b);
            wrappedText(loadedWLNKMails.back(), MARGIN, 480, SCREEN_W - 2 * MARGIN, 46, 6, &fonts::FreeSans18pt7b);
        } else if (messages > 0 && loadedAPRSMessages.size() > 0) {
            const String& message = loadedAPRSMessages.back();
            int comma = message.indexOf(",");
            text("Last message (" + String(messages) + " saved)", MARGIN, 440, &fonts::FreeSans12pt7b);
            text(message.substring(0, comma), MARGIN, 490, &fonts::FreeSansBold18pt7b);
            wrappedText(message.substring(comma + 1), MARGIN, 525, SCREEN_W - 2 * MARGIN, 46, 5, &fonts::FreeSans18pt7b);
        }
        text("Touch the screen or press a button", SCREEN_W / 2, 890, &fonts::FreeSans12pt7b, lgfx::textdatum_t::middle_center);
        present();
        waitRefresh();
        drawsSinceClean = 0;
    }

    void loadMessages() {
        if (MSG_Utils::getNumAPRSMessages() > 0) MSG_Utils::loadMessagesFromMemory(0);
        if (lastArrivalIsMail) loadSavedMails();
    }

    void goToSleep() {
        logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "T5S3", "Screen sleeping");
        asleep = true;
        T5S3_Board::setBacklight(0);
        loadMessages();
        drawSleepScreen();
        setCpuFrequencyMhz(80);
        nextGpsRead     = millis() + gpsIntervals[gpsIntervalIndex] * 1000;
        gpsWindowOpen   = false;
        lastUsbCheck    = 0;
    }

    void wake() {
        setCpuFrequencyMhz(240);
        asleep          = false;
        touchDown       = true;         // this touch only wakes the screen
        touchLastSeen   = millis();
        buttonsHeld     = true;
        lastActivity    = millis();
        toastText       = "";
        T5S3_Board::setBacklight(lightLevels[lightIndex]);
        drawScreen(true);
        logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "T5S3", "Screen awake");
    }

    void sleepIfPossible() {
        if (!asleep || bluetoothActive || operationDone || transmitFlag) return;
        if (MSG_Utils::hasMessagesToSend()) return;
        if (lastUsbCheck == 0 || millis() - lastUsbCheck > 5000) {
            usbPresent      = T5S3_Board::usbConnected();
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
            uint32_t windowTime = millis() - gpsWindowStart;
            bool fresh = gps.location.isValid() && gps.location.age() + 250 < windowTime && gps.location.age() > 200;
            if (!fresh && windowTime < GPS_WINDOW_MAX) return;
            gpsWindowOpen   = false;
            nextGpsRead     = gpsWindowStart + interval;
        }
        int32_t sleepTime = disableGPS ? interval : (int32_t)(nextGpsRead - millis());
        if (MSG_Utils::hasAcksPending()) sleepTime = min(sleepTime, (int32_t)10000);
        if (sleepTime < 20) return;
        T5S3_Board::lightSleep(sleepTime);
    }

    // ------------------------------------------------------------ public

    void begin() {
        preferences.begin("epaper", false);
        lightIndex          = min<uint8_t>(preferences.getUChar("light", 0), sizeof(lightLevels) - 1);
        sleepIndex          = min<uint8_t>(preferences.getUChar("sleep", 0), sizeof(sleepTimes) / sizeof(sleepTimes[0]) - 1);
        gpsIntervalIndex    = min<uint8_t>(preferences.getUChar("gpsInterval", 1), sizeof(gpsIntervals) - 1);

        epdReady = epd.init_without_reset(false);
        pinMode(BOARD_SDCARD_CS, OUTPUT);           // it was the "free" pin for the panel driver
        digitalWrite(BOARD_SDCARD_CS, HIGH);
        if (!epdReady) logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "T5S3", "E-paper init failed (PSRAM?)");
        epd.setAutoDisplay(false);
        epd.setRotation(0);
        epd.setTextWrap(false);
        T5S3_Board::touchBegin();
        T5S3_Board::setBacklight(lightLevels[lightIndex]);
    }

    void start() {
        uiStarted       = true;
        lastActivity    = millis();
        knownMessages   = MSG_Utils::getNumAPRSMessages();
        knownMails      = MSG_Utils::getNumWLNKMails();
        drawScreen(true);
    }

    void bootMessage(const String& title, const String* const lines[], int count) {
        beginDraw(epd_mode_t::epd_text);
        epd.fillScreen(WHITE_);
        text(title, SCREEN_W / 2, 330, &fonts::FreeSansBold24pt7b, lgfx::textdatum_t::middle_center);
        int y = 430;
        for (int i = 0; i < count; i++) {
            String line = *lines[i];
            line.trim();
            if (line == "") continue;
            text(line, SCREEN_W / 2, y, &fonts::FreeSans12pt7b, lgfx::textdatum_t::middle_center);
            y += 50;
        }
        present();
    }

    void bootScreen(const String& version) {
        currentBeacon = &Config.beacons[myBeaconsIndex];        // the main loop is not running yet
        beginDraw(epd_mode_t::epd_text);
        epd.fillScreen(WHITE_);
        drawStationTitle();
        text("by CE2RXU", SCREEN_W / 2, 860, &fonts::FreeSansBold18pt7b, lgfx::textdatum_t::middle_center);
        text("v" + versionNumber + "  " + version, SCREEN_W / 2, 910, &fonts::FreeSans18pt7b, lgfx::textdatum_t::middle_center);
        present();
    }

    void showPoweredOff() {
        const String line1 = "Powered off";
        const String line2 = "Press BOOT to start";
        const String* const lines[] = {&line1, &line2};
        bootMessage("LoRa Tracker", lines, 2);
        waitRefresh();
    }

    void syncRtc() {                    // with a GPS position the time comes from the satellites
        if (disableGPS || (lastRtcSync != 0 && millis() - lastRtcSync < RTC_SYNC_TIME)) return;
        if (!gps.location.isValid() || gps.location.age() > 2000 || gps.time.age() > 500 || !gps.date.isValid()) return;
        if (gps.date.year() < 2026 || gps.date.year() >= 2080) return;
        lastRtcSync = max(1UL, millis());
        if (T5S3_Board::rtcWrite(now())) {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "T5S3", "RTC set from GPS");
        } else {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "T5S3", "RTC not found");
        }
    }

    void loop() {
        checkRails();
        syncRtc();

        int messages = MSG_Utils::getNumAPRSMessages();
        int mails    = MSG_Utils::getNumWLNKMails();
        if (messages != knownMessages || mails != knownMails) {
            bool isNew = messages > knownMessages || mails > knownMails;
            if (mails > knownMails) {
                lastArrivalIsMail = true;
            } else if (messages > knownMessages) {
                lastArrivalIsMail = false;
            }
            knownMessages   = messages;
            knownMails      = mails;
            if (asleep && isNew) {              // only a message for us changes the sleeping screen
                loadMessages();
                setCpuFrequencyMhz(240);
                drawSleepScreen();
                setCpuFrequencyMhz(80);
            } else if (!asleep && screen == SCREEN_MESSAGE_LIST) {
                loadMessages();
                drawScreen();
            }
        }

        if (millis() - lastInputPoll >= 20) {
            lastInputPoll = millis();
            TouchState touch;
            uint8_t pressed = newButton();
            bool touched    = newTouch(touch);
            if (pressed != 0 || touched) lastActivity = millis();
            if (asleep) {
                if (pressed != 0 || touched) wake();
                return;
            }
            if (pressed == 1) {
                goToSleep();
                return;
            } else if (pressed == 2 || (touched && touch.home)) {
                go(SCREEN_LAUNCHER);
            } else if (touched) {
                press(touch.x, touch.y);
            }
        }
        if (asleep) return;

        if (toastVisible && millis() - toastTime > TOAST_TIME) {
            toastVisible = false;
            drawScreen();
        }
        updateLive();

        if (sleepTimes[sleepIndex] != 0 && !bluetoothActive && millis() - lastActivity > sleepTimes[sleepIndex] * 1000UL) goToSleep();
    }

}


// ---------------------------------------------------------------- display.h: messages from the rest of the firmware

void displaySetup() {
    EPAPER_UI::begin();
}

void displayToggle(bool toggle) {}      // the sleep of this screen is handled in EPAPER_UI

void displayShow(const String& header, const String& line1, const String& line2, const String& line3, const String& line4, const String& line5, int wait) {
    const String* const lines[] = {&line1, &line2, &line3, &line4, &line5};
    if (!uiStarted) {
        String title = header;
        title.trim();
        EPAPER_UI::bootMessage(title, lines, 5);
        delay(min(wait, 1500));
        return;
    }
    String message = header;            // running: short notice that does not stop the tracker
    message.trim();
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
