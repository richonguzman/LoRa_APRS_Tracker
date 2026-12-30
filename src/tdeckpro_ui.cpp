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
#include "lora_utils.h"
#include "winlink_utils.h"
#include "station_utils.h"
#include "sleep_utils.h"

// Same screens as the T5S3 E-Paper (epaper_ui.cpp), designed for 240x320 and with a real keyboard

#define SCREEN_W            240
#define SCREEN_H            320
#define HEADER_H            28
#define MARGIN              8
#define TITLE_LINE_H        3           // lines of the boot and sleep screens
#define BUTTON_BORDER       2
#define TILE_BORDER         3           // boxes of the launcher
#define ROW_H               36
#define ROWS_PER_PAGE       8
#define MESSAGE_ROW_H       42
#define MESSAGES_PER_PAGE   6
#define INFO_ROW_H          21
#define APRS_MSG_MAX        67
#define FULL_REFRESH_EVERY  15          // partial refreshes leave some ghosting
#define LIVE_INTERVAL       10000       // min time between refreshes of the screens with changing data
#define WINLINK_INTERVAL    2000
#define TOAST_TIME          4000
#define TOAST_MAX_LINES     10
#define TEST_BOX            30
#define SLEEP_CLEAN_TIME    (24 * 60 * 60 * 1000UL)     // the sleeping screen can stay for days
#define GPS_WINDOW_MAX      1500        // max time awake waiting for a fresh GPS position
#define GPS_ECO_INTERVAL    10000       // max between GPS reads in Eco Mode: the sooner it has a position the sooner it is off
#define GPS_MAX_AGE         10000       // for the beacon with comment

#define BLACK_              0x000000u    // rgb888
#define WHITE_              0xFFFFFFu

extern Configuration            Config;
extern Beacon                   *currentBeacon;
extern logging::Logger          logger;
extern TinyGPSPlus              gps;
extern LoraType                 *currentLoRaType;
extern uint8_t                  loraIndex;
extern uint8_t                  myBeaconsIndex;
extern int                      myBeaconsSize;
extern bool                     statusUpdate;
extern uint32_t                 statusTime;
extern bool                     sendStartTelemetry;
extern uint32_t                 lastTxTime;
extern bool                     disableGPS;
extern bool                     gpsIsActive;            // false while GPS Eco Mode has it off
extern bool                     smartBeaconActive;
extern bool                     sendUpdate;
extern bool                     digipeaterActive;
extern bool                     sosActive;
extern bool                     winlinkCommentState;
extern uint8_t                  winlinkStatus;          // 0 = no session, 1-4 = login steps, 5 = logged
extern std::vector<String>      loadedWLNKMails;
extern bool                     bluetoothActive;
extern bool                     operationDone;
extern bool                     transmitFlag;
extern String                   versionNumber;
extern String                   versionDate;
extern std::vector<String>      loadedAPRSMessages;
extern std::vector<String>      outputMessagesBuffer;
extern std::vector<String>      outputAckRequestBuffer;
extern const char*              symbolArray[];
extern int                      symbolArraySize;
extern const uint8_t            *symbolsAPRS[];

GxEPD2_310_GDEQ031T10   *panel          = nullptr;      // created when the board revision (reset pin) is known
M5Canvas                canvas;
uint8_t                 partialRefreshes = FULL_REFRESH_EVERY;      // first one is full
uint32_t                shownImage      = 0;            // hash of what the display shows

const lgfx::IFont* const FONT_SMALL     = &fonts::DejaVu12;
const lgfx::IFont* const FONT_TEXT      = &fonts::FreeSans9pt7b;
const lgfx::IFont* const FONT_BOLD      = &fonts::FreeSansBold9pt7b;
const lgfx::IFont* const FONT_BIG       = &fonts::FreeSansBold12pt7b;
const lgfx::IFont* const FONT_HUGE      = &fonts::FreeSansBold18pt7b;


// ---------------------------------------------------------------- state

enum Screen {
    SCREEN_LAUNCHER, SCREEN_SETTINGS, SCREEN_TEST, SCREEN_APP2, SCREEN_APP3, SCREEN_APP4, SCREEN_APRS, SCREEN_APRS_MENU, SCREEN_CONFIG,
    SCREEN_MESSAGES, SCREEN_MESSAGE_LIST, SCREEN_MESSAGE, SCREEN_THURSDAY, SCREEN_EDITOR, SCREEN_CONFIRM,
    SCREEN_STATIONS, SCREEN_STATION, SCREEN_REPORTS, SCREEN_REPORT, SCREEN_EXTRAS, SCREEN_CHOICE, SCREEN_CONFIG_STATION, SCREEN_CONFIG_SYMBOL,
    SCREEN_CONFIG_BEACON, SCREEN_CONFIG_LORA, SCREEN_FREQUENCY, SCREEN_CONFIG_BATTERY, SCREEN_CONFIG_BLUETOOTH, SCREEN_CONFIG_MAIL,
    SCREEN_WINLINK, SCREEN_WL_LOGIN, SCREEN_WL_MAILBOX, SCREEN_WL_MAIL, SCREEN_WL_COMPOSE, SCREEN_WL_SAVED, SCREEN_WL_SAVED_MAIL, SCREEN_WL_ALIAS,    // see winlinkScreen()
    SCREEN_COUNT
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

enum EditorMode {
    EDITOR_TEXT,
    EDITOR_CALLSIGN,                    // only A-Z, 0-9 and "-"
    EDITOR_NUMBER                       // the printed numbers, "." and "-" work without sym
};

struct Editor {
    String  title;
    String  label;
    String  text;
    size_t  maxLength;
    EditorMode mode;
    String  enterLabel;
    Screen  backScreen;
    std::function<void(const String&)> done;
    bool    allowEmpty;
};

struct Choice {
    String  title;
    std::vector<String> options;
    int     current;
    Screen  backScreen;
    std::function<void(int)> done;
};

struct Confirm {
    String  title;
    String  text;
    Screen  backScreen;
    std::function<void()> action;
};

const uint16_t  sleepTimes[]        = {30, 60, 300, 0};         // seconds, 0 = never
const char*     sleepNames[]        = {"30 s", "1 min", "5 min", "Never"};

Preferences     preferences;
bool            vibration           = true;
uint8_t         sleepIndex          = 0;
bool            loraIsOff           = false;            // Board Settings: the radio sleeps, nothing is sent or received

bool            asleep              = false;
uint32_t        lastActivity        = 0;
uint32_t        sleepStart          = 0;
uint32_t        lastSleepDraw       = 0;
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
Choice          choice;
int             listPages[SCREEN_COUNT] = {};           // of the lists with more rows than the display
int             messagePage         = 0;
int             messageIndex        = 0;
int             stationPage         = 0;
String          selectedStation     = "";
Screen          stationsBackScreen  = SCREEN_APRS_MENU;     // the list opens from two screens
uint8_t         selectedReport      = 0;
int             mailNumber          = 0;                // mail in the server
int             savedMailPage       = 0;
int             savedMailIndex      = 0;
int             knownMails          = 0;
bool            lastArrivalIsMail   = false;            // for the sleeping screen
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
        const bool fromDialog = screen == SCREEN_EDITOR || screen == SCREEN_CHOICE || screen == SCREEN_CONFIRM || screen == SCREEN_CONFIG_SYMBOL;
        if (!fromDialog || newScreen == SCREEN_CHOICE) listPages[newScreen] = 0;     // after changing a value the list stays in its page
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

    int wrappedText(const String& value, int x, int y, int width, int lineHeight, int maxLines, const lgfx::IFont* font, bool draw = true) {     // draw = false: only to know its height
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
            if (draw) text(pending.substring(0, length), x, y + line * lineHeight, font);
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

    void drawFrame(int x, int y, int w, int h, int radius, int border) {        // white box with a solid border
        canvas.fillRoundRect(x, y, w, h, radius, BLACK_);
        canvas.fillRoundRect(x + border, y + border, w - 2 * border, h - 2 * border, radius - border, WHITE_);
    }

    void button(int x, int y, int w, int h, const String& label, std::function<void()> action, bool filled = false) {
        if (filled) {
            canvas.fillRoundRect(x, y, w, h, 6, BLACK_);
        } else {
            drawFrame(x, y, w, h, 6, BUTTON_BORDER);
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

    void infoRow(int y, const String& label, const String& value) {
        text(label, MARGIN, y, FONT_BOLD);
        canvas.setFont(FONT_BOLD);
        const int space = SCREEN_W - 2 * MARGIN - 8 - canvas.textWidth(label.c_str());
        text(fitText(value, space, FONT_TEXT), SCREEN_W - MARGIN, y, FONT_TEXT, lgfx::textdatum_t::middle_right);
    }

    void pager(int* page, int pages, const char* previous = "Newer", const char* next = "Older") {
        if (pages < 2) return;
        if (*page > 0) button(MARGIN, 287, 76, 29, previous, [page]() { (*page)--; needsDraw = true; });
        text(String(*page + 1) + " / " + String(pages), SCREEN_W / 2, 302, FONT_TEXT, lgfx::textdatum_t::middle_center);
        if (*page < pages - 1) button(SCREEN_W - MARGIN - 76, 287, 76, 29, next, [page]() { (*page)++; needsDraw = true; });
    }

    void list(const std::vector<Item>& items, bool numbered = false) {
        const int total     = items.size();
        const int perPage   = total <= ROWS_PER_PAGE ? ROWS_PER_PAGE : ROWS_PER_PAGE - 1;       // room for the page buttons
        const int pages     = max(1, (total + perPage - 1) / perPage);
        int& page           = listPages[screen];
        page                = constrain(page, 0, pages - 1);
        int y = HEADER_H + 2;
        for (int i = page * perPage; i < min(total, (page + 1) * perPage); i++) {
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
        pager(&page, pages, "Back", "More");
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
        const int textWidth = SCREEN_W - 2 * MARGIN - 12;
        const int y = HEADER_H + 6;
        const int h = max(94, wrappedText(toastText, 0, 0, textWidth, 20, TOAST_MAX_LINES, FONT_BOLD, false) + 14);     // as high as its text
        canvas.fillRect(MARGIN - 4, y, SCREEN_W - 2 * MARGIN + 8, h, WHITE_);
        for (int i = 0; i < 3; i++) canvas.drawRect(MARGIN - 4 + i, y + i, SCREEN_W - 2 * MARGIN + 8 - 2 * i, h - 2 * i, BLACK_);
        wrappedText(toastText, MARGIN + 6, y + 17, textWidth, 20, TOAST_MAX_LINES, FONT_BOLD);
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

    void drawStationTitle() {                       // same place and fonts in the boot and sleep screens
        const String& callsign = Config.beacons[myBeaconsIndex].callsign;
        centered("LoRa APRS Tracker", 48, FONT_BOLD);
        canvas.fillRect(0, 65, SCREEN_W, TITLE_LINE_H, BLACK_);
        canvas.fillRect(0, 114, SCREEN_W, TITLE_LINE_H, BLACK_);
        if (APRSPacketLib::checkNocall(callsign)) {
            centered("NO CALLSIGN", 93, FONT_BIG);
        } else {
            centered(callsign, 94, FONT_HUGE);
        }
    }

    void drawAuthor(const String& version) {
        centered("by CE2RXU", 270, FONT_BOLD);
        centered("v" + versionNumber + "  " + version, 296, FONT_TEXT);
    }

    void bootScreen(const String& version) {
        canvas.fillScreen(WHITE_);
        drawStationTitle();
        drawAuthor(version);
        present(true);
    }

    void webConfigScreen(const String& network, const String& password, const String& address) {
        canvas.fillScreen(WHITE_);
        header("Phone setup");
        text("1. Join this WiFi:", MARGIN, 54, &fonts::FreeSansBold9pt7b);
        text(network, 28, 82, &fonts::FreeSansBold12pt7b);
        text("Password:", 28, 112, &fonts::FreeSans9pt7b);
        text(password == "1234567890" ? password : String("(your own)"), 28, 138, &fonts::FreeSansBold12pt7b);     // only the default one is shown
        text("2. Open in the browser:", MARGIN, 186, &fonts::FreeSansBold9pt7b);
        text(address, 28, 214, &fonts::FreeSansBold12pt7b);
        text("3. Set your callsign, save", MARGIN, 262, &fonts::FreeSansBold9pt7b);
        centered("or press a key to do it here", 304, FONT_TEXT);
        present(true);
    }

    // ------------------------------------------------------------ screens

    bool callsignMissing() {
        return APRSPacketLib::checkNocall(currentBeacon->callsign);
    }

    bool readyToSend() {                            // warns if LoRa is off or there is no callsign to transmit
        if (loraIsOff) {
            toast("LoRa is off: turn it on in Board Settings");
            return false;
        }
        if (!callsignMissing()) return true;
        toast("Set your callsign first: LoRa APRS > Menu > Configuration");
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

    String bluetoothLabel() {
        if (Config.bluetooth.active && currentBeacon->ecoMode == 2) return "Off (Eco)";     // on again with a beacon without it
        return Config.bluetooth.active ? "On" : "Off";
    }

    uint16_t screenSleepTime() {        // seconds, 0 = never. ecoMode 2 needs the screen sleeping, or the board never sleeps
        if (sleepTimes[sleepIndex] == 0 && currentBeacon->ecoMode == 2) return sleepTimes[0];
        return sleepTimes[sleepIndex];
    }

    String screenSleepLabel() {
        if (screenSleepTime() != sleepTimes[sleepIndex]) return String(sleepNames[0]) + " (Eco)";     // "Never" is still saved for the other modes
        return sleepNames[sleepIndex];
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
        drawFrame(x, y, w, h, 10, TILE_BORDER);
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
        button(MARGIN, 100, SCREEN_W - 2 * MARGIN, 26, "Board Settings", []() { go(SCREEN_SETTINGS); }, true);
        const int messages = MSG_Utils::getNumAPRSMessages();
        tile(0, 0, "LoRa APRS", "Tracker", loraIsOff ? String("LoRa OFF") : messages == 0 ? String("") : String(messages) + (messages == 1 ? " msg" : " msgs"), SCREEN_APRS);
        tile(1, 0, "MAPs?", "soon", "", SCREEN_APP2);
        tile(0, 1, "E-Pub", "Reader", "soon", SCREEN_APP3);
        tile(1, 1, "App 4", "soon", "", SCREEN_APP4);
        centered("v" + versionNumber + "  " + versionDate, 310, FONT_SMALL);
    }

    void drawPlaceholder(const String& title) {
        header(title, true);
        centered("Coming soon", 150, FONT_BIG);
        centered(loraIsOff ? "LoRa is off" : "APRS keeps running", 185, FONT_TEXT);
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

    void sleepLoRa() {
        loraIsOff       = false;
        LoRa_Utils::sleepRadio();
        operationDone   = false;
        transmitFlag    = false;
        loraIsOff       = true;
    }

    void setLoRa(bool on) {                 // it stays like this after a restart
        preferences.putBool("loraOff", !on);
        if (on) {
            loraIsOff       = false;
            LoRa_Utils::setup();            // same steps as when the board starts
            transmitFlag    = true;
            operationDone   = true;         // the main loop starts to listen
        } else {
            closeWinlinkSession();
            outputMessagesBuffer.clear();
            outputAckRequestBuffer.clear();
            sleepLoRa();
            SLEEP_Utils::gpsWakeUp();       // GPS Eco Mode needs beacons to turn it on again
        }
        logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "TDeckPro", "LoRa %s", on ? "on" : "off");
        needsDraw = true;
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
            {"LoRa", loraIsOff ? "Off" : "On", []() {
                if (loraIsOff) {
                    setLoRa(true);
                } else {
                    askConfirm("LoRa", "Turn LoRa off? No beacons and no messages, not even the pending ones.", []() {
                        setLoRa(false);
                        go(SCREEN_SETTINGS);
                    });
                }
            }},
            {"Screen sleep", screenSleepLabel(), []() {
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
        if (!readyToSend()) return;
        if (disableGPS) {
            toast("GPS is off: no position to send");
            return;
        }
        sendUpdate = true;
        toast(gpsIsActive && gps.location.isValid() ? "Sending beacon" : "Beacon goes out when GPS has a position");
        SLEEP_Utils::gpsWakeUp();
    }

    void openStations(Screen back) {
        stationsBackScreen  = back;
        stationPage         = 0;
        go(SCREEN_STATIONS);
    }

    uint32_t shownTxTime = 0;       // lastTxTime of the screen being shown

    String lastTxLabel() {
        static uint32_t txTime  = 0;
        static time_t txClock   = 0;
        if (lastTxTime == 0) return "---";
        const uint32_t minutes  = (millis() - lastTxTime) / 60000;
        const String age        = minutes < 60 ? String(minutes) + " min" : String(minutes / 60) + " h";
        if (year() < 2026) return age + " ago";         // no date from the GPS yet
        if (txTime != lastTxTime || txClock == 0) {     // only once for each packet: the seconds do not move between refreshes
            txTime  = lastTxTime;
            txClock = now() - (millis() - lastTxTime) / 1000;
        }
        return Utils::createTimeString(txClock) + " (" + age + ")";
    }

    void drawAprs() {
        shownTxTime = lastTxTime;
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
            text(gpsIsActive ? String(gps.satellites.value()) + " satellites" : String("GPS asleep"), SCREEN_W / 2 + 12, 122, FONT_TEXT);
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
            loraIsOff ? String("OFF") : "F" + String(loraIndex + 1) + "  " + String(currentLoRaType->frequency / 1000000.0, 3),
            MSG_Utils::getLastHeardTracker(),
            winlinkStatus != 0 ? String("paused: Winlink") : lastTxLabel()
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
        list({
            {"Messages",        String(MSG_Utils::getNumAPRSMessages()), []() { go(SCREEN_MESSAGES); }},
            {"Configuration",   "", []() { go(SCREEN_CONFIG); }},
            {"Reports",         "", []() { go(SCREEN_REPORTS); }},
            {"Heard Stations",  heardStations.empty() ? String("") : String(heardStations.size()), []() { openStations(SCREEN_APRS_MENU); }},
            {"Winlink / Mail",  winlinkStatus == 0 ? "" : winlinkStatus == 5 ? "open" : "login...", []() { go(SCREEN_WINLINK); }},
            {"Extras",          digipeaterActive ? "digi on" : "", []() { go(SCREEN_EXTRAS); }}
        }, true);
    }

    void openEditor(const Editor& newEditor) {
        editor = newEditor;
        go(SCREEN_EDITOR);
    }

    // ------------------------------------------------------------ configuration

    const char* onOff(bool value) {
        return value ? "On" : "Off";
    }

    void openChoice(const String& title, const std::vector<String>& options, int current, std::function<void(int)> done) {
        choice = {title, options, current, screen, done};
        go(SCREEN_CHOICE);
    }

    void drawChoice() {
        header(choice.title, true, choice.backScreen);
        std::vector<Item> items;
        for (int i = 0; i < (int)choice.options.size(); i++) {
            items.push_back({choice.options[i], i == choice.current ? "<" : "", [i]() {
                auto done = choice.done;            // it may open another screen
                go(choice.backScreen);
                done(i);
            }});
        }
        list(items);
    }

    void saveConfig() {
        if (!Config.writeFile()) toast("Configuration could not be saved");
    }

    // set() returns false when the value is not valid: the editor stays open
    void configText(const String& title, const String& label, const String& current, size_t maxLength, EditorMode mode, bool allowEmpty, std::function<bool(const String&)> set) {
        const Screen back = screen;
        openEditor({title, label, current, maxLength, mode, "Save", back, [set, back](const String& value) {
            if (!set(value)) {
                toast("Value not valid");
                return;
            }
            go(back);
            saveConfig();
        }, allowEmpty});
    }

    void configNumber(const String& title, const String& unit, int* target, int minimum, int maximum) {
        const String label = unit + " (" + String(minimum) + " - " + String(maximum) + ")";
        configText(title, label, String(*target), 4, EDITOR_NUMBER, false, [target, minimum, maximum](const String& value) {
            const int number = value.toInt();
            if (number < minimum || number > maximum) return false;
            *target = number;
            return true;
        });
    }

    void toggle(bool* target) {
        *target     = !*target;
        needsDraw   = true;
        saveConfig();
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

    String frequencyLabel() {
        return "F" + String(loraIndex + 1) + "  " + String(currentLoRaType->frequency / 1000000.0, 3);
    }

    void drawConfig() {
        header("Configuration", true, SCREEN_APRS_MENU);
        list({
            {"My station",      callsignMissing() ? String("NOT SET") : currentBeacon->callsign, []() { go(SCREEN_CONFIG_STATION); }},
            {"Beacon",          currentBeacon->smartBeaconActive ? "Smart" : "Fixed", []() { go(SCREEN_CONFIG_BEACON); }},
            {"LoRa",            frequencyLabel(), []() { go(SCREEN_CONFIG_LORA); }},
            {"Battery, telemetry", "", []() { go(SCREEN_CONFIG_BATTERY); }},
            {"Bluetooth",       bluetoothLabel(), []() { go(SCREEN_CONFIG_BLUETOOTH); }},
            {"Mail",            "", []() { go(SCREEN_CONFIG_MAIL); }},
            {"Web configuration", "", openWebConfig}
        });
    }

    void setMicE(const String& value) {
        currentBeacon->micE = value;
        saveConfig();
        beaconChanged();
    }

    void editMicE() {
        static const char* codes[]  = {"", "111", "110", "101", "100", "011", "010", "001", "000"};
        int current = 0;
        for (int i = 1; i < 9; i++) if (currentBeacon->micE == codes[i]) current = i;
        openChoice("Mic-E", {"Off", "Off duty", "En route", "In service", "Returning", "Committed", "Special", "Priority", "EMERGENCY"}, current, [](int index) {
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

    void chooseProfile() {
        std::vector<String> names;
        for (int i = 0; i < myBeaconsSize; i++) names.push_back(fitText(profileName(i), SCREEN_W - 2 * MARGIN - 24, FONT_BOLD));
        openChoice("Profile", names, myBeaconsIndex, [](int index) {
            myBeaconsIndex  = index;
            currentBeacon   = &Config.beacons[myBeaconsIndex];
            if (!SLEEP_Utils::gpsEcoModeActive()) SLEEP_Utils::gpsWakeUp();      // the profile before could have it asleep
            STATION_Utils::saveIndex(0, myBeaconsIndex);
            beaconChanged();
        });
    }

    void drawConfigStation() {
        static const char* ambiguity[] = {"None", "110 m", "1.1 km", "11 km"};
        header("My station", true, SCREEN_CONFIG);
        list({
            {"Profile",         profileName(myBeaconsIndex), chooseProfile},
            {"Callsign",        callsignMissing() ? String("NOT SET") : currentBeacon->callsign, []() {
                configText("Callsign", "Like CE2RXU-7", callsignMissing() ? String("") : currentBeacon->callsign, 9, EDITOR_CALLSIGN, false, [](const String& value) {
                    if (value.length() < 3 || APRSPacketLib::checkNocall(value)) return false;
                    currentBeacon->callsign = value;
                    beaconChanged();
                    return true;
                });
            }},
            {"Profile name",    currentBeacon->profileLabel, []() {
                configText("Profile name", "It is not sent", currentBeacon->profileLabel, 14, EDITOR_TEXT, true, [](const String& value) {
                    currentBeacon->profileLabel = value;
                    return true;
                });
            }},
            {"Symbol",          currentBeacon->symbol, []() { go(SCREEN_CONFIG_SYMBOL); }},
            {"Overlay",         currentBeacon->overlay, []() {
                openChoice("Overlay", {"/  primary table", "\\  alternate table", "Letter or number..."}, currentBeacon->overlay == "/" ? 0 : currentBeacon->overlay == "\\" ? 1 : 2, [](int index) {     // this keyboard has no "\"
                    if (index < 2) {
                        currentBeacon->overlay = index == 0 ? "/" : "\\";
                        saveConfig();
                        return;
                    }
                    configText("Overlay", "Letter or number", "", 1, EDITOR_CALLSIGN, false, [](const String& value) {
                        if (value == "-") return false;
                        currentBeacon->overlay = value;
                        return true;
                    });
                });
            }},
            {"Comment",         currentBeacon->comment, []() {
                configText("Comment", "In some beacons", currentBeacon->comment, 43, EDITOR_TEXT, true, [](const String& value) {
                    currentBeacon->comment = value;
                    return true;
                });
            }},
            {"Status",          currentBeacon->status, []() {
                configText("Status", "Sent once", currentBeacon->status, 62, EDITOR_TEXT, true, [](const String& value) {
                    currentBeacon->status = value;
                    beaconChanged();
                    return true;
                });
            }},
            {"Mic-E",           APRSPacketLib::validateMicE(currentBeacon->micE) ? String(miceName(currentBeacon->micE)) : String("Off"), editMicE},
            {"Ambiguity",       ambiguity[constrain(currentBeacon->ambiguityLevel, 0, 3)], []() {
                openChoice("Position ambiguity", {"None", "~110 m", "~1.1 km", "~11 km"}, currentBeacon->ambiguityLevel, [](int index) {
                    currentBeacon->ambiguityLevel = index;
                    saveConfig();
                });
            }}
        });
    }

    void drawConfigSymbol() {
        header("Symbol", true, SCREEN_CONFIG_STATION);
        const int size = 48;
        for (int i = 0; i < symbolArraySize && i < 25; i++) {
            const int x = (i % 5) * size;
            const int y = HEADER_H + 4 + (i / 5) * size;
            const bool selected = currentBeacon->overlay == "/" && currentBeacon->symbol == symbolArray[i];
            for (int border = 0; border < (selected ? 4 : 1); border++) canvas.drawRect(x + 2 + border, y + 2 + border, size - 4 - 2 * border, size - 4 - 2 * border, BLACK_);
            drawBitmap(symbolsAPRS[i], x + 8, y + 10, 2);
            buttons.push_back({(int16_t)x, (int16_t)y, (int16_t)size, (int16_t)size, [i]() {
                currentBeacon->symbol   = symbolArray[i];
                currentBeacon->overlay  = "/";          // these drawings belong to the primary table
                go(SCREEN_CONFIG_STATION);
                saveConfig();
            }});
        }
        button(MARGIN, 280, SCREEN_W - 2 * MARGIN, 35, "Other symbol", []() {
            go(SCREEN_CONFIG_STATION);
            configText("Symbol", "Symbol character", currentBeacon->symbol, 1, EDITOR_TEXT, false, [](const String& value) {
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
            configText("Path", "Between commas", Config.path, 30, EDITOR_TEXT, true, [](const String& value) {
                Config.path = value;
                Config.path.toUpperCase();
                return true;
            });
        });
    }

    void drawConfigBeacon() {
        static const char* speeds[] = {"Runner", "Bike", "Car", "Sailboat", "Motorboat"};
        static const char* ecoModes[] = {"Off", "GPS", "GPS + Board"};
        header("Beacon", true, SCREEN_CONFIG);
        list({
            {"Smart Beacon",    onOff(currentBeacon->smartBeaconActive), []() { toggle(&currentBeacon->smartBeaconActive); }},
            {"Type",            speeds[currentBeacon->smartBeaconSetting < 5 ? currentBeacon->smartBeaconSetting : 0], []() {
                openChoice("Smart Beacon type", {"Runner", "Bike", "Car / motorcycle", "Sailboat", "Motorboat"}, currentBeacon->smartBeaconSetting, [](int index) {
                    currentBeacon->smartBeaconSetting = index;
                    saveConfig();
                });
            }},
            {"Eco Mode",        ecoModes[currentBeacon->ecoMode < 3 ? currentBeacon->ecoMode : 0], []() {
                openChoice("Eco Mode", {"Disabled", "GPS sleeps", "GPS + Board sleep"}, currentBeacon->ecoMode, [](int index) {
                    currentBeacon->ecoMode = index;     // BLE: the main loop turns it on or off
                    saveConfig();
                    if (SLEEP_Utils::gpsEcoModeActive()) {
                        toast(index == 2 ? "GPS off between beacons, Bluetooth off" : "GPS is off between beacons: turns are not detected");
                    } else {
                        SLEEP_Utils::gpsWakeUp();
                    }
                });
            }},
            {"Fixed, every",    String(Config.nonSmartBeaconRate) + " min", []() { configNumber("Fixed beacon", "Minutes", &Config.nonSmartBeaconRate, 5, 999); }},
            {"If not moving",   String(Config.standingUpdateTime) + " min", []() { configNumber("If not moving", "Minutes", &Config.standingUpdateTime, 15, 999); }},
            {"Comment every",   String(Config.sendCommentAfterXBeacons), []() { configNumber("Comment every", "Beacons", &Config.sendCommentAfterXBeacons, 1, 99); }},
            {"Send",            Config.sendAltitude ? "Altitude" : "Speed, course", []() { toggle(&Config.sendAltitude); }},
            {"Path",            Config.path == "" ? String("Direct") : Config.path, editPath},
            {"Keep stations",   String(Config.rememberStationTime) + " min", []() { configNumber("Keep stations", "Minutes", &Config.rememberStationTime, 15, 999); }}
        });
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
        list({
            {"In use",          frequencyLabel() + " MHz", []() { go(SCREEN_FREQUENCY); }},
            {"Edit F" + String(loraIndex + 1), String(currentLoRaType->frequency / 1000000.0, 4) + " MHz", []() {
                const String label = "MHz (" + String(RADIO_MIN_FREQ / 1000000) + " - " + String(RADIO_MAX_FREQ / 1000000) + ")";
                configText("Frequency F" + String(loraIndex + 1), label, String(currentLoRaType->frequency / 1000000.0, 4), 8, EDITOR_NUMBER, false, [](const String& value) {
                    const long frequency = lround(value.toDouble() * 1000000.0);
                    if (frequency < RADIO_MIN_FREQ || frequency > RADIO_MAX_FREQ) return false;
                    currentLoRaType->frequency = frequency;
                    LoRa_Utils::applyLoRaType();
                    return true;
                });
            }},
            {"Spreading factor", "SF" + String(currentLoRaType->spreadingFactor), []() {
                openChoice("Spreading factor", {"SF7", "SF8", "SF9", "SF10", "SF11", "SF12"}, currentLoRaType->spreadingFactor - 7, [](int index) {
                    currentLoRaType->spreadingFactor = index + 7;
                    loraChanged();
                });
            }},
            {"Bandwidth",       bandwidthLabel(currentLoRaType->signalBandwidth), []() {
                static const long bandwidths[] = {62500, 125000, 250000, 500000};
                int current = -1;
                for (int i = 0; i < 4; i++) if (currentLoRaType->signalBandwidth == bandwidths[i]) current = i;
                openChoice("Bandwidth", {"62.5 kHz", "125 kHz", "250 kHz", "500 kHz"}, current, [](int index) {
                    currentLoRaType->signalBandwidth = bandwidths[index];
                    loraChanged();
                });
            }},
            {"Coding rate",     "4:" + String(currentLoRaType->codingRate4), []() {
                openChoice("Coding rate", {"4:5", "4:6", "4:7", "4:8"}, currentLoRaType->codingRate4 - 5, [](int index) {
                    currentLoRaType->codingRate4 = index + 5;
                    loraChanged();
                });
            }},
            {"Power",           String(currentLoRaType->power) + " dBm", []() {
                static const int powers[] = {2, 5, 10, 14, 17, 20, 22};
                int current = -1;
                for (int i = 0; i < 7; i++) if (currentLoRaType->power == powers[i]) current = i;
                openChoice("Power", {"2 dBm", "5 dBm", "10 dBm", "14 dBm", "17 dBm", "20 dBm", "22 dBm"}, current, [](int index) {
                    currentLoRaType->power = LoRa_Utils::validPower(powers[index]);
                    loraChanged();
                });
            }},
            {"Wait free channel", onOff(Config.cadActive), []() { toggle(&Config.cadActive); }}
        });
    }

    void drawFrequency() {
        header("Choose frequency", true, SCREEN_CONFIG_LORA);
        const int count = Config.loraTypes.size();
        const int rowH  = min(64, (SCREEN_H - HEADER_H - 8) / max(1, count));
        for (int i = 0; i < count; i++) {
            const LoraType& type    = Config.loraTypes[i];
            const int y             = HEADER_H + 6 + i * rowH;
            const bool inUse        = i == loraIndex;
            const uint32_t color    = inUse ? WHITE_ : BLACK_;
            const bool blocked      = type.frequency < RADIO_MIN_FREQ || type.frequency > RADIO_MAX_FREQ;
            if (inUse) {
                canvas.fillRoundRect(MARGIN, y, SCREEN_W - 2 * MARGIN, rowH - 6, 6, BLACK_);
            } else {
                drawFrame(MARGIN, y, SCREEN_W - 2 * MARGIN, rowH - 6, 6, BUTTON_BORDER);
            }
            text("F" + String(i + 1) + "  " + String(type.frequency / 1000000.0, 3) + " MHz", MARGIN + 10, y + rowH / 2 - 14, FONT_BIG, lgfx::textdatum_t::middle_left, color);
            text("SF" + String(type.spreadingFactor) + "  4:" + String(type.codingRate4) + "  " + bandwidthLabel(type.signalBandwidth) + (blocked ? "  no Tx" : ""), MARGIN + 10, y + rowH / 2 + 10, FONT_TEXT, lgfx::textdatum_t::middle_left, color);
            addButton(0, y, SCREEN_W, rowH, [i]() {
                loraIndex       = i;
                currentLoRaType = &Config.loraTypes[loraIndex];
                STATION_Utils::saveIndex(1, loraIndex);
                LoRa_Utils::applyLoRaType();
                go(SCREEN_CONFIG_LORA);
            });
        }
    }

    void drawConfigBattery() {
        header("Battery, telemetry", true, SCREEN_CONFIG);
        const int mode = !Config.battery.sendVoltage ? 0 : (Config.battery.voltageAsTelemetry ? 2 : 1);
        static const char* modes[] = {"No", "In comment", "Telemetry"};
        list({
            {"Send voltage",    modes[mode], [mode]() {
                openChoice("Send voltage", {"No", "In the comment", "As telemetry"}, mode, [](int index) {
                    Config.battery.sendVoltage          = index != 0;
                    Config.battery.voltageAsTelemetry   = index == 2;
                    saveConfig();
                    sendStartTelemetry = true;
                });
            }},
            {"In every beacon", onOff(Config.battery.sendVoltageAlways), []() { toggle(&Config.battery.sendVoltageAlways); }},
            {"Power off if low", onOff(Config.battery.monitorVoltage), []() {
                if (!Config.battery.monitorVoltage && BQ_Power::batteryVoltage() < 1.5) {
                    toast("No battery reading: not enabled");       // it would power off at once
                    return;
                }
                toggle(&Config.battery.monitorVoltage);
            }},
            {"Low voltage",     String(Config.battery.sleepVoltage, 2) + " V", []() {
                configText("Low voltage", "Volts (2.5 - 3.7)", String(Config.battery.sleepVoltage, 2), 4, EDITOR_NUMBER, false, [](const String& value) {
                    const float voltage = value.toFloat();
                    if (voltage < 2.5 || voltage > 3.7) return false;
                    Config.battery.sleepVoltage = voltage;
                    return true;
                });
            }},
            {"Weather sensor",  onOff(Config.telemetry.active), []() {
                toggle(&Config.telemetry.active);
                toast("Restart the board to apply it");
            }},
            {"Send sensor data", onOff(Config.telemetry.sendTelemetry), []() {
                sendStartTelemetry = true;
                toggle(&Config.telemetry.sendTelemetry);
            }},
            {"Temp. correction", String(Config.telemetry.temperatureCorrection, 1) + " C", []() {
                configText("Temperature", "C (-5 to 5)", String(Config.telemetry.temperatureCorrection, 1), 4, EDITOR_NUMBER, false, [](const String& value) {
                    const float correction = value.toFloat();
                    if (correction < -5 || correction > 5) return false;
                    Config.telemetry.temperatureCorrection = correction;
                    return true;
                });
            }}
        });
    }

    void drawConfigBluetooth() {
        header("Bluetooth", true, SCREEN_CONFIG);
        list({
            {"Bluetooth (BLE)", bluetoothLabel(), []() {
                askConfirm("Bluetooth", Config.bluetooth.active ? "Turn Bluetooth off and restart?" : "Turn Bluetooth on and restart? The board does not sleep while it is on.", []() {
                    Config.bluetooth.active = !Config.bluetooth.active;
                    saveConfig();
                    restart("Bluetooth changed");
                });
            }},
            {"Name",            Config.bluetooth.deviceName, []() {
                configText("Bluetooth name", "After a restart", Config.bluetooth.deviceName, 20, EDITOR_TEXT, false, [](const String& value) {
                    Config.bluetooth.deviceName = value;
                    return true;
                });
            }},
            {"Protocol",        Config.bluetooth.useKISS ? "KISS" : "TNC2", []() {
                if (!bluetoothActive) {
                    toggle(&Config.bluetooth.useKISS);
                    return;
                }
                askConfirm("Protocol", "Change the protocol and restart?", []() {       // the BLE service depends on it
                    Config.bluetooth.useKISS = !Config.bluetooth.useKISS;
                    saveConfig();
                    restart("Bluetooth changed");
                });
            }},
            {"Send GPS (NMEA)", onOff(Config.bluetooth.sendNMEA), []() { toggle(&Config.bluetooth.sendNMEA); }}
        });
    }

    void drawConfigMail() {
        header("Mail", true, SCREEN_CONFIG);
        list({
            {"Email",           Config.email, []() {
                configText("Email", "For Send email (GPS)", Config.email, 45, EDITOR_TEXT, true, [](const String& value) {
                    Config.email = value;
                    return true;
                });
            }},
            {"Winlink password", Config.winlink.password == "" ? "Not set" : "******", []() {
                configText("Winlink", "Password", "", 20, EDITOR_TEXT, false, [](const String& value) {
                    Config.winlink.password = value;
                    return true;
                });
            }}
        });
    }

    // ------------------------------------------------------------ messages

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
        openEditor({"To " + station, "Message", "", APRS_MSG_MAX, EDITOR_TEXT, "Send", back, [station](const String& value) {
            MSG_Utils::addToOutputBuffer(0, station, value);
            go(SCREEN_MESSAGES);
            toast("Sending to " + station);
        }});
    }

    void writeMessage() {
        if (!readyToSend()) return;
        openEditor({"Write message", "To (callsign)", "", 9, EDITOR_CALLSIGN, "Next", SCREEN_MESSAGES, [](const String& value) {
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
            if (readyToSend()) sendMessageTo(sender, SCREEN_MESSAGE);
        };
        button(MARGIN, 276, SCREEN_W - 2 * MARGIN, 38, "Reply", enterAction, true);
    }

    void thursdayMessage(const String& title, const String& station, const String& prefix) {
        if (!readyToSend()) return;
        openEditor({title, "Message", "Happy #APRSThursday from LoRa Tracker 73!", APRS_MSG_MAX - prefix.length(), EDITOR_TEXT, "Send", SCREEN_THURSDAY, [station, prefix](const String& value) {
            MSG_Utils::addToOutputBuffer(0, station, prefix + value);
            go(SCREEN_THURSDAY);
            toast("Sending to " + station);
        }});
    }

    void thursdayCommand(const String& command, const String& notice) {
        if (!readyToSend()) return;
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

    String courseLabel(const HeardStation& station) {       // "294  WNW"
        String label = courseTo(station);
        label.replace(" ", "  ");
        return label;
    }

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
            text(courseLabel(station), SCREEN_W / 2, y + 31, FONT_TEXT);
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
        infoRow(y += INFO_ROW_H, "Course to it", courseLabel(station));
        infoRow(y += INFO_ROW_H, "Pos", station.hasPosition ? String(station.latitude, 4) + "  " + String(station.longitude, 4) : String("---"));
        infoRow(y += INFO_ROW_H, "Moving", station.speed > 0 ? String(station.speed) + " km/h  " + String(station.course) + "  " + TinyGPSPlus::cardinal(station.course) : String("---"));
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
            if (readyToSend()) sendMessageTo(callsign, SCREEN_STATION);
        };
        button(MARGIN, 285, SCREEN_W - 2 * MARGIN, 31, "Send message", enterAction, true);
    }

    // ------------------------------------------------------------ reports

    const char* const reportNames[REPORT_COUNT] = {"Weather", "Hospital", "Police", "Fire station"};

    void requestSelectedReport() {
        if (!readyToSend()) return;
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

    // ------------------------------------------------------------ extras

    void sendEmailWithGPS() {
        if (!readyToSend()) return;
        if (Config.email == "") {
            toast("Set your email first: Configuration > Mail");
        } else if (botBusy()) {
            toast("Wait for the previous answer from 9M2PJU-4");
        } else {
            botRequested(REPORT_EMAIL);
            MSG_Utils::addToOutputBuffer(0, "9M2PJU-4", "posmsg " + Config.email);
            toast("Requesting email to " + Config.email);
        }
    }

    bool positionReady() {
        if (!readyToSend()) return false;
        if (!disableGPS && gps.location.isValid() && gps.location.age() < GPS_MAX_AGE) return true;
        toast(disableGPS ? "GPS is off: no position to send" : gpsIsActive ? "No GPS position yet" : "GPS was sleeping: try again when it has a position");
        SLEEP_Utils::gpsWakeUp();
        return false;
    }

    void beaconWithComment() {
        if (!positionReady()) return;
        openEditor({"Beacon + comment", "Only for this one", "", APRS_MSG_MAX, EDITOR_TEXT, "Send", SCREEN_EXTRAS, [](const String& value) {
            if (!positionReady()) return;
            const String packet = commentBeaconPacket(value);
            go(SCREEN_EXTRAS);
            toast("Beacon sent: " + value);
            LoRa_Utils::sendNewPacket(packet);
        }});
    }

    void drawExtras() {
        header("Extras", true, SCREEN_APRS_MENU);
        list({
            {"Send email (GPS)", "", sendEmailWithGPS},
            {"Digipeater",      onOff(digipeaterActive), []() {
                digipeaterActive = !digipeaterActive;
                logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "Main", "%s", digipeaterActive ? "Digipeater ON" : "Digipeater OFF");
                needsDraw = true;
            }},
            {"S.O.S.",          onOff(sosActive), []() {
                sosActive = !sosActive;             // same as the other boards: only the state changes
                logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "Main", "S.O.S Mode %s", sosActive ? "ON" : "OFF");
                needsDraw = true;
                if (sosActive) toast("S.O.S. does not transmit anything yet");
            }},
            {"Beacon + comment", "", beaconWithComment}
        });
    }

    // ------------------------------------------------------------ winlink

    bool winlinkScreen() {
        return screen >= SCREEN_WINLINK && screen <= SCREEN_WL_ALIAS;
    }

    void startWinlinkLogin() {
        if (!readyToSend()) return;
        if (!winlinkPasswordSet()) {
            toast("Set your Winlink password first: Configuration > Mail");
            return;
        }
        closeWinlinkSession();
        WINLINK_Utils::login();
        go(SCREEN_WL_LOGIN);
    }

    void openSavedMails() {
        if (MSG_Utils::getNumWLNKMails() == 0) {
            toast("No mails saved");
            return;
        }
        savedMailPage = 0;
        go(SCREEN_WL_SAVED);
    }

    void deleteSavedMails() {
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
    }

    void drawPending(int y) {
        const int pending = MSG_Utils::getPendingMessagesTo("WLNK-1");
        if (pending > 0) centered("Waiting for WLNK-1: " + String(pending), y, FONT_BOLD);
    }

    void drawWinlink() {
        header("Winlink", true, SCREEN_APRS_MENU);
        std::vector<Item> items;
        if (winlinkStatus == 5) {
            items.push_back({"Mailbox", "Session open", []() { go(SCREEN_WL_MAILBOX); }});
        } else if (winlinkStatus != 0) {
            items.push_back({"Login", "In progress", []() { go(SCREEN_WL_LOGIN); }});
        } else {
            items.push_back({"Login", "", startWinlinkLogin});
        }
        items.push_back({"Saved mails", String(MSG_Utils::getNumWLNKMails()), openSavedMails});
        items.push_back({"Delete saved mails", "", deleteSavedMails});
        items.push_back({"Comment \"winlink\"", onOff(winlinkCommentState), []() {
            winlinkCommentState = !winlinkCommentState;
            needsDraw = true;
        }});
        if (winlinkStatus == 5) {
            items.push_back({"Forget session", "no log out", []() {
                askConfirm("Winlink", "Close the session only in this board? Use it if WLNK-1 does not answer.", []() {
                    closeWinlinkSession();
                    go(SCREEN_WINLINK);
                });
            }});
        }
        list(items);
        if (winlinkStatus != 0) wrappedText("Smart Beacon is paused while the session is open.", MARGIN, 235, SCREEN_W - 2 * MARGIN, 20, 3, FONT_TEXT);
    }

    void drawWinlinkLogin() {
        const char* const steps[] = {"Contacting WLNK-1", "Waiting for the challenge", "Challenge answered", "Checking the answer"};
        header("Winlink login", true, SCREEN_WINLINK);
        if (winlinkStatus == 0) {
            centered("No answer", 80, FONT_BIG);
            wrappedText("An iGate near you has to hear you and also transmit the answers to LoRa.", MARGIN, 120, SCREEN_W - 2 * MARGIN, 22, 5, FONT_TEXT);
            enterAction = startWinlinkLogin;
            button(MARGIN, 276, SCREEN_W - 2 * MARGIN, 38, "Try again", enterAction, true);
            return;
        }
        for (int i = 0; i < 4; i++) {
            const int y = 62 + i * 36;
            if (winlinkStatus > i + 1) {
                canvas.fillCircle(18, y, 7, BLACK_);
            } else {
                canvas.drawCircle(18, y, 7, BLACK_);
                if (winlinkStatus == i + 1) canvas.fillCircle(18, y, 3, BLACK_);
            }
            text(steps[i], 32, y, winlinkStatus == i + 1 && i != 1 ? FONT_BOLD : FONT_TEXT);        // the longest one does not fit in bold
        }
        centered("It can take some minutes", 225, FONT_TEXT);
        button(MARGIN, 276, SCREEN_W - 2 * MARGIN, 38, "Cancel", []() {
            closeWinlinkSession();
            go(SCREEN_WINLINK);
        });
    }

    void writeMailLine() {
        const String title = mail.replyTo > 0 ? "Reply to mail " + String(mail.replyTo) : String("Write mail");
        openEditor({title, "Line " + String(mail.lines.size() + 1), "", APRS_MSG_MAX, EDITOR_TEXT, "Add", mail.lines.empty() ? SCREEN_WL_MAILBOX : SCREEN_WL_COMPOSE, [](const String& value) {
            if (!addMailLine(value)) {
                toast("That line is already in the mail");
                return;
            }
            go(SCREEN_WL_COMPOSE);
        }});
    }

    void writeMail() {
        mail = {0, "", "", {}};
        openEditor({"Write mail", "To", "", 40, EDITOR_TEXT, "Next", SCREEN_WL_MAILBOX, [](const String& addressee) {
            if (!validAddress(addressee)) {
                toast("Address not valid");
                return;
            }
            mail.addressee = addressee;
            const size_t maxSubject = APRS_MSG_MAX - 4 - addressee.length();        // "SP addressee subject" goes in one message
            openEditor({"Write mail", "Subject", "", maxSubject, EDITOR_TEXT, "Next", SCREEN_WL_MAILBOX, [](const String& subject) {
                mail.subject = subject;
                writeMailLine();
            }});
        }});
    }

    void sendMail() {
        if (winlinkStatus != 5) {
            toast("The session is not open");
            return;
        }
        sendWrittenMail();
        go(SCREEN_WL_MAILBOX);
    }

    void drawCompose() {
        header(mail.replyTo > 0 ? "Reply to mail " + String(mail.replyTo) : String("Write mail"), true, SCREEN_WL_MAILBOX);
        int y = HEADER_H + 14;
        if (mail.replyTo == 0) {
            infoRow(y, "To", mail.addressee);
            infoRow(y += INFO_ROW_H, "Subject", mail.subject);
            y += INFO_ROW_H;
        }
        canvas.drawFastHLine(MARGIN, y - 9, SCREEN_W - 2 * MARGIN, BLACK_);
        y += 4;
        const int lineH = 18;
        for (size_t i = 0; i < mail.lines.size(); i++) {        // the last ones if they do not fit
            int freeLines = (240 - y) / lineH;
            if (mail.lines.size() - i > 2 && mail.lines.size() > 3) freeLines = min(freeLines, 1);
            if (freeLines < 1) break;
            y = wrappedText(mail.lines[i], MARGIN, y, SCREEN_W - 2 * MARGIN, lineH, freeLines, FONT_TEXT) + 2;
        }
        if (mail.lines.size() < 5) button(MARGIN, 243, 108, 32, "Add line", writeMailLine);
        button(SCREEN_W - MARGIN - 108, 243, 108, 32, "Discard", []() {
            mail = {0, "", "", {}};
            go(SCREEN_WL_MAILBOX);
        });
        enterAction = sendMail;
        button(MARGIN, 281, SCREEN_W - 2 * MARGIN, 35, "Send mail", enterAction, true);
    }

    void openMailNumber() {
        openEditor({"Mail by number", "Number in the list", "", 3, EDITOR_NUMBER, "Open", SCREEN_WL_MAILBOX, [](const String& value) {
            if (value.toInt() < 1) {
                toast("Number not valid");
                return;
            }
            mailNumber = value.toInt();
            go(SCREEN_WL_MAIL);
        }});
    }

    void drawMailbox() {
        header("Winlink mailbox", true, SCREEN_WINLINK);
        list({
            {"List pending mails", "", []() { winlinkCommand("L"); needsDraw = true; }},
            {"Mail by number",  "read...", openMailNumber},
            {"Write mail",      "", writeMail},
            {"Received",        String(MSG_Utils::getNumWLNKMails()), openSavedMails},
            {"Alias",           "", []() { go(SCREEN_WL_ALIAS); }},
            {"Log out",         "", []() { winlinkCommand("B"); go(SCREEN_WINLINK); }}
        });
        drawPending(262);
        centered("Answers go to Received", 298, FONT_TEXT);
    }

    void forwardMail() {
        openEditor({"Forward mail " + String(mailNumber), "To", "", 40, EDITOR_TEXT, "Send", SCREEN_WL_MAIL, [](const String& addressee) {
            if (!validAddress(addressee)) {
                toast("Address not valid");
                return;
            }
            winlinkCommand("F" + String(mailNumber) + " " + addressee);
            go(SCREEN_WL_MAILBOX);
        }});
    }

    void drawServerMail() {
        header("Mail " + String(mailNumber), true, SCREEN_WL_MAILBOX);
        list({
            {"Read",    "", []() { winlinkCommand("R" + String(mailNumber)); go(SCREEN_WL_MAILBOX); }},
            {"Reply",   "", []() { mail = {mailNumber, "", "", {}}; writeMailLine(); }},
            {"Forward", "", forwardMail},
            {"Delete",  "", []() {
                askConfirm("Delete", "Delete mail " + String(mailNumber) + " from the Winlink server?", []() {
                    winlinkCommand("K" + String(mailNumber));
                    go(SCREEN_WL_MAILBOX);
                });
            }}
        });
    }

    void drawSavedMails() {
        header("Saved mails", true, winlinkStatus == 5 ? SCREEN_WL_MAILBOX : SCREEN_WINLINK);
        loadSavedMails();
        const int total = loadedWLNKMails.size();
        const int pages = max(1, (total + MESSAGES_PER_PAGE - 1) / MESSAGES_PER_PAGE);
        savedMailPage   = constrain(savedMailPage, 0, pages - 1);
        for (int i = 0; i < MESSAGES_PER_PAGE; i++) {
            const int index = total - 1 - (savedMailPage * MESSAGES_PER_PAGE + i);      // newest first
            if (index < 0) break;
            const int y = HEADER_H + 2 + i * MESSAGE_ROW_H;
            wrappedText(loadedWLNKMails[index], MARGIN, y + 11, SCREEN_W - 2 * MARGIN, 19, 2, FONT_TEXT);
            canvas.drawFastHLine(MARGIN, y + MESSAGE_ROW_H - 1, SCREEN_W - 2 * MARGIN, BLACK_);
            addButton(0, y, SCREEN_W, MESSAGE_ROW_H, [index]() {
                savedMailIndex = index;
                go(SCREEN_WL_SAVED_MAIL);
            });
        }
        pager(&savedMailPage, pages);
    }

    void drawSavedMail() {
        header("Saved mail", true, SCREEN_WL_SAVED);
        if (savedMailIndex < 0 || savedMailIndex >= (int)loadedWLNKMails.size()) return;
        String body = loadedWLNKMails[savedMailIndex];
        body.trim();
        wrappedText(body, MARGIN, 48, SCREEN_W - 2 * MARGIN, 22, 10, FONT_TEXT);
        // one mail can come in several messages: previous / next in the order they arrived
        if (savedMailIndex > 0) button(MARGIN, 281, 108, 35, "Previous", []() { savedMailIndex--; needsDraw = true; });
        if (savedMailIndex < (int)loadedWLNKMails.size() - 1) button(SCREEN_W - MARGIN - 108, 281, 108, 35, "Next", []() { savedMailIndex++; needsDraw = true; });
    }

    void createAlias() {
        openEditor({"Create alias", "Alias (short name)", "", 12, EDITOR_TEXT, "Next", SCREEN_WL_ALIAS, [](const String& alias) {
            if (!validAddress(alias)) {
                toast("Alias not valid");
                return;
            }
            openEditor({"Alias " + alias, "Complete address", "", 45, EDITOR_TEXT, "Create", SCREEN_WL_ALIAS, [alias](const String& address) {
                if (!validAddress(address)) {
                    toast("Address not valid");
                    return;
                }
                winlinkCommand("A " + alias + "=" + address);
                go(SCREEN_WL_ALIAS);
            }});
        }});
    }

    void deleteAlias() {
        openEditor({"Delete alias", "Alias to delete", "", 12, EDITOR_TEXT, "Delete", SCREEN_WL_ALIAS, [](const String& alias) {
            if (!validAddress(alias)) {
                toast("Alias not valid");
                return;
            }
            winlinkCommand("A " + alias + "=");
            go(SCREEN_WL_ALIAS);
        }});
    }

    void drawAlias() {
        header("Winlink alias", true, SCREEN_WL_MAILBOX);
        list({
            {"Create alias",    "", createAlias},
            {"Delete alias",    "", deleteAlias},
            {"List all alias",  "", []() { winlinkCommand("AL"); needsDraw = true; }}
        });
        drawPending(170);
        centered("Answers go to Received", 200, FONT_TEXT);
    }

    // ------------------------------------------------------------ editor

    void editorDone() {
        String value = editor.text;
        value.trim();
        if (value.length() == 0 && !editor.allowEmpty) return;
        auto done = editor.done;                    // it may open another editor
        done(value);
    }

    int printedNumber(char key) {                   // 1-9 are printed on some letters. -1 = not a number
        if (isdigit(key)) return key - '0';
        const char* const letters   = "wersdfzxc";
        const char* found           = key == 0 ? nullptr : strchr(letters, tolower(key));
        return found == nullptr ? -1 : found - letters + 1;
    }

    void editorKey(char key) {
        if (key == KEY_ENTER) {
            editorDone();
            return;
        }
        if (key == KEY_BACKSPACE) {
            if (editor.text.length() > 0) editor.text.remove(editor.text.length() - 1);
        } else if (editor.text.length() < editor.maxLength) {
            if (editor.mode == EDITOR_CALLSIGN) {
                key = toupper(key);
                if (!isalnum(key) && key != '-') return;
            } else if (editor.mode == EDITOR_NUMBER) {
                const int number    = printedNumber(key);
                const char symbol   = tolower(key) == 'm' ? '.' : tolower(key) == 'i' ? '-' : key;
                if (number < 0 && symbol != '.' && symbol != '-') return;
                key = number < 0 ? symbol : '0' + number;
            }
            editor.text += key;
        }
        needsDraw = true;
    }

    void drawEditor() {
        header(editor.title, true, editor.backScreen);
        text(fitText(editor.label, 162, FONT_TEXT), MARGIN, 46, FONT_TEXT);
        text(String(editor.text.length()) + " / " + String(editor.maxLength), SCREEN_W - MARGIN, 46, FONT_TEXT, lgfx::textdatum_t::middle_right);
        const bool oneLine  = editor.mode != EDITOR_TEXT;
        const int h         = oneLine ? 48 : 148;
        canvas.drawRect(MARGIN, 60, SCREEN_W - 2 * MARGIN, h, BLACK_);
        canvas.drawRect(MARGIN + 1, 61, SCREEN_W - 2 * MARGIN - 2, h - 2, BLACK_);
        if (oneLine) {
            text(editor.text + "_", MARGIN + 8, 84, FONT_BIG);
            centered(editor.mode == EDITOR_NUMBER ? "0: sym + microphone" : "Numbers and dash: sym", 128, FONT_TEXT);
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
        if (winlinkScreen()) return String(winlinkStatus) + "," + String(MSG_Utils::getNumWLNKMails()) + "," + String(MSG_Utils::getPendingMessagesTo("WLNK-1"));
        if (screen != SCREEN_LAUNCHER && screen != SCREEN_APRS) return "";
        String data = Utils::createTimeString(now()).substring(0, 5) + String(batteryLevel()) + currentBeacon->callsign + String(MSG_Utils::getNumAPRSMessages());
        if (screen == SCREEN_APRS) {
            data += String(gpsIsActive) + String(winlinkStatus) + "," + MSG_Utils::getLastHeardTracker() + "," + String((millis() - lastTxTime) / 60000) + "," + String(lastTxTime != 0) + String(gps.satellites.value());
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
            case SCREEN_APP2:           drawPlaceholder("MAPs?"); break;
            case SCREEN_APP3:           drawPlaceholder("E-Pub Reader"); break;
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
            case SCREEN_EXTRAS:         drawExtras(); break;
            case SCREEN_CHOICE:             drawChoice(); break;
            case SCREEN_CONFIG_STATION:     drawConfigStation(); break;
            case SCREEN_CONFIG_SYMBOL:      drawConfigSymbol(); break;
            case SCREEN_CONFIG_BEACON:      drawConfigBeacon(); break;
            case SCREEN_CONFIG_LORA:        drawConfigLoRa(); break;
            case SCREEN_FREQUENCY:          drawFrequency(); break;
            case SCREEN_CONFIG_BATTERY:     drawConfigBattery(); break;
            case SCREEN_CONFIG_BLUETOOTH:   drawConfigBluetooth(); break;
            case SCREEN_CONFIG_MAIL:        drawConfigMail(); break;
            case SCREEN_WINLINK:        drawWinlink(); break;
            case SCREEN_WL_LOGIN:       drawWinlinkLogin(); break;
            case SCREEN_WL_MAILBOX:     drawMailbox(); break;
            case SCREEN_WL_MAIL:        drawServerMail(); break;
            case SCREEN_WL_COMPOSE:     drawCompose(); break;
            case SCREEN_WL_SAVED:       drawSavedMails(); break;
            case SCREEN_WL_SAVED_MAIL:  drawSavedMail(); break;
            case SCREEN_WL_ALIAS:       drawAlias(); break;
            case SCREEN_COUNT:          break;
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
            const int number = printedNumber(key);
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
        if (lastArrivalIsMail) loadSavedMails();
        canvas.fillScreen(WHITE_);
        drawStationTitle();
        if (lastArrivalIsMail && loadedWLNKMails.size() > 0) {
            text("Winlink mail", MARGIN, 134, FONT_BOLD);
            text(String(MSG_Utils::getNumWLNKMails()) + " saved", SCREEN_W - MARGIN, 134, FONT_TEXT, lgfx::textdatum_t::middle_right);
            wrappedText(loadedWLNKMails.back(), MARGIN, 158, SCREEN_W - 2 * MARGIN, 20, 5, FONT_TEXT);
        } else if (messages > 0 && loadedAPRSMessages.size() > 0) {
            const String& message   = loadedAPRSMessages.back();
            const int comma         = message.indexOf(",");
            String body             = message.substring(comma + 1);
            body.trim();
            text(message.substring(0, comma), MARGIN, 134, FONT_BOLD);
            text(String(messages) + " saved", SCREEN_W - MARGIN, 134, FONT_TEXT, lgfx::textdatum_t::middle_right);
            wrappedText(body, MARGIN, 158, SCREEN_W - 2 * MARGIN, 20, 5, FONT_TEXT);
        }
        centered(loraIsOff ? "(Sleeping, LoRa is OFF)" : "(Sleeping, LoRa listening)", 284, FONT_TEXT);
        centered("Press a key or touch to wake", 306, FONT_TEXT);
        present(true);
        lastSleepDraw = millis();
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
        nextGpsRead     = millis() + GPS_READ_INTERVAL;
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

    void toastNow(const String& value) {
        if (asleep || !uiStarted) return;
        toast(value);
        drawScreen();
    }

    // ------------------------------------------------------------ public

    void begin() {
        preferences.begin("tdeckpro", false);
        vibration           = preferences.getBool("vibration", true);
        sleepIndex          = min<uint8_t>(preferences.getUChar("sleep", 0), sizeof(sleepTimes) / sizeof(sleepTimes[0]) - 1);
        loraIsOff           = preferences.getBool("loraOff", false);
        panel = new GxEPD2_310_GDEQ031T10(EPD_CS, EPD_DC, TDeckPro_Board::isV11() ? EPD_RST_V11 : -1, EPD_BUSY);
        panel->selectSPI(SPI, SPISettings(4000000, MSBFIRST, SPI_MODE0));       // same bus as LoRa
        panel->init(0, true, 20, false);
        canvas.setColorDepth(1);
        if (canvas.createSprite(SCREEN_W, SCREEN_H) == nullptr) logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "TDeckPro", "No memory for the display");
        canvas.setTextWrap(false);
        TDeckPro_Input::setup();
        panel->setBusyCallback([](const void*) {       // the refresh takes 0.7 s: keys and touches are not lost
            if (uiStarted) TDeckPro_Input::poll();
            delay(1);
        });
    }

    void start() {
        uiStarted       = true;
        currentBeacon   = &Config.beacons[myBeaconsIndex];
        if (loraIsOff) sleepLoRa();
        knownMessages   = MSG_Utils::getNumAPRSMessages();
        knownMails      = MSG_Utils::getNumWLNKMails();
        BATTERY_Utils::monitor();
        partialRefreshes = FULL_REFRESH_EVERY;
        drawScreen();
        lastActivity    = millis();
    }

    void loop() {
        TDeckPro_Board::gpsCheck();
        const int messages  = MSG_Utils::getNumAPRSMessages();
        const int mails     = MSG_Utils::getNumWLNKMails();
        if (messages != knownMessages || mails != knownMails) {
            const bool isNew = messages > knownMessages || mails > knownMails;
            if (isNew) lastArrivalIsMail = mails > knownMails;
            if (isNew && vibration) TDeckPro_Board::vibrate();
            if (asleep && isNew) {      // only a message for us changes the sleeping screen
                setCpuFrequencyMhz(240);
                drawSleepScreen();
                setCpuFrequencyMhz(80);
            }
            knownMessages   = messages;
            knownMails      = mails;
            if (screen == SCREEN_MESSAGE_LIST && messages > 0) MSG_Utils::loadMessagesFromMemory(0);
            if (screen == SCREEN_MESSAGE_LIST || screen == SCREEN_MESSAGES || screen == SCREEN_APRS || screen == SCREEN_LAUNCHER || screen == SCREEN_APRS_MENU) needsDraw = true;
        }

        const bool pressed = TDeckPro_Board::bootButtonPressed();
        const bool newPress = pressed && !bootButtonHeld;
        bootButtonHeld = pressed;
        if (asleep) {
            TDeckPro_Input::poll();
            if (newPress || TDeckPro_Input::lastActivity() > sleepStart) {
                wake();
            } else if (millis() - lastSleepDraw > SLEEP_CLEAN_TIME) {
                setCpuFrequencyMhz(240);
                drawSleepScreen();                  // full refresh: every pixel moves
                setCpuFrequencyMhz(80);
            }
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
        if (screen == SCREEN_APRS && shownTxTime != lastTxTime && !toastVisible) needsDraw = true;      // just sent: do not wait for the next live check
        if (!needsDraw && millis() - lastLiveCheck > (winlinkScreen() ? WINLINK_INTERVAL : LIVE_INTERVAL)) {
            lastLiveCheck   = millis();
            needsDraw       = getLiveData() != liveData;
            if (needsDraw && screen == SCREEN_WL_LOGIN && winlinkStatus == 5) screen = SCREEN_WL_MAILBOX;
        }
        if (needsDraw) drawScreen();
        if (screenSleepTime() != 0 && !bluetoothActive && millis() - lastActivity > screenSleepTime() * 1000UL) goToSleep();
    }

    void sleepIfPossible() {
        if (!asleep || bluetoothActive || operationDone || transmitFlag || TDeckPro_Board::gpsIsChanging()) return;
        if (MSG_Utils::hasMessagesToSend()) return;
        if (currentBeacon->ecoMode != 2) {      // only the screen sleeps
            delay(10);
            return;
        }
        if (lastUsbCheck == 0 || millis() - lastUsbCheck > 5000) {
            usbPresent      = BQ_Power::usbConnected();
            lastUsbCheck    = millis();
        }
        if (usbPresent) {               // light sleep closes the USB port: no logs, no upload
            delay(10);
            return;
        }

        if (!disableGPS && !gpsIsActive) {      // Eco Mode: nothing to read until the main loop turns it on again
            int32_t ecoTime = SLEEP_Utils::gpsWakeUpIn() + 20;
            if (smartBeaconActive) ecoTime = min(ecoTime, (int32_t)(lastTxTime + Config.standingUpdateTime * 60 * 1000 - millis()) + 20);
            if (MSG_Utils::hasAcksPending()) ecoTime = min(ecoTime, (int32_t)10000);
            gpsWindowOpen   = false;
            nextGpsRead     = millis() + max(ecoTime, (int32_t)0) + 1000;
            if (ecoTime >= 20 && TDeckPro_Board::lightSleep(ecoTime)) wake();
            return;
        }

        const bool ecoSearch = SLEEP_Utils::gpsEcoModeActive() && !loraIsOff;
        if (!disableGPS && !gpsWindowOpen && (int32_t)(millis() - nextGpsRead) >= 0) {
            gpsWindowOpen   = true;
            gpsWindowStart  = millis();
        }
        if (gpsWindowOpen) {            // awake until the main loop has used a fresh position (all its sentences)
            const uint32_t windowTime = millis() - gpsWindowStart;
            const bool fresh = gps.location.isValid() && gps.location.age() + 250 < windowTime && gps.location.age() > 200;
            if (!fresh && windowTime < GPS_WINDOW_MAX) return;
            gpsWindowOpen   = false;
            nextGpsRead     = ecoSearch ? gpsWindowStart + GPS_ECO_INTERVAL : nextGpsReadTime(gpsWindowStart);
        }
        int32_t sleepTime = disableGPS ? GPS_READ_INTERVAL : (int32_t)(nextGpsRead - millis());
        if (MSG_Utils::hasAcksPending()) sleepTime = min(sleepTime, (int32_t)10000);
        if (sleepTime < 20) return;
        (void)gps.location.lat();       // already used: after sleeping only a new position can be sent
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

    bool leaveWebConfig() {
        TDeckPro_Input::poll();
        char key;
        return TDeckPro_Input::readKey(key);
    }

    void showPoweredOff(const char* button) {       // like the boot screen
        canvas.fillScreen(WHITE_);
        drawStationTitle();
        centered("Powered off", 178, FONT_BIG);
        centered("Press " + String(button) + " to start", 206, FONT_TEXT);
        drawAuthor(versionDate);
        present(true);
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
