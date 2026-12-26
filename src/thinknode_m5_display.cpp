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

#ifdef THINKNODE_M5

#include <Fonts/FreeMonoBold9pt7b.h>
#include <GxEPD2_BW.h>
#include <logger.h>
#include <SPI.h>
#include "thinknode_m5_board.h"
#include "configuration.h"
#include "station_utils.h"
#include "display.h"

#define SYMBOL_HEIGHT       14
#define SYMBOL_WIDTH        16

#define LINE_CHARS          21          // same as the oled screens: the menus are made for this width
#define CHAR_WIDTH          9.5
#define LINE_HEIGHT         23
#define FIRST_LINE_Y        58
#define MAIN_SCREEN_TIME    15 * 1000   // main screen has a clock with seconds: do not refresh it every second. Its rows
                                        // alternate every 5 seconds, with 10 (or a multiple) always the same ones would be seen
#define FULL_REFRESH_EVERY  30          // fast refreshes leave shadows

SPIClass epdSPI(HSPI);                  // the other one is used by LoRa
GxEPD2_BW<GxEPD2_154_D67, GxEPD2_154_D67::HEIGHT> display(GxEPD2_154_D67(EPD_CS, EPD_DC, EPD_RST, EPD_BUSY));

extern Configuration        Config;
extern logging::Logger      logger;
extern Beacon               *currentBeacon;
extern int                  menuDisplay;
extern bool                 symbolAvailable;
extern int                  symbolArraySize;
extern const char*          symbolArray[];
extern const uint8_t        *symbolsAPRS[];

String      shownText           = "";
bool        shownMainScreen     = false;
uint32_t    shownTime           = 0;
int         fastRefreshes       = 0;


void displaySetup() {
    STATION_Utils::loadIndex(2);        // Screen Brightness value
    epdSPI.begin(EPD_SCLK, -1, EPD_MOSI, EPD_CS);
    display.epd2.selectSPI(epdSPI, SPISettings(4000000, MSBFIRST, SPI_MODE0));
    display.init(0, true, 10, false);
    display.setRotation(Config.display.turn180 ? 2 : 0);
    display.setTextColor(GxEPD_BLACK);
    display.setTextWrap(false);
}

void displayToggle(bool toggle) {
    if (!toggle) ThinkNodeM5_Board::setBacklight(false);    // e-paper keeps the image: only the light is turned off
}

int drawLine(const String& line, int y) {                   // returns position of the next line
    display.setFont(&FreeMonoBold9pt7b);
    int column = 0;
    for (size_t i = 0; i < line.length(); i++) {
        if (column == LINE_CHARS) {
            column = 0;
            y += LINE_HEIGHT;
        }
        if (line[i] != ' ') {
            display.setCursor(int(column * CHAR_WIDTH), y);
            display.print(line[i]);
        }
        column++;
    }
    return y + LINE_HEIGHT;
}

void drawSymbol() {
    int symbol = -1;
    for (int i = 0; i < symbolArraySize; i++) {
        if (currentBeacon->symbol == symbolArray[i]) {
            symbol = i;
            break;
        }
    }
    symbolAvailable = symbol >= 0;
    if (!symbolAvailable) return;
    const uint8_t *bitMap = symbolsAPRS[symbol];
    for (int y = 0; y < SYMBOL_HEIGHT; y++) {               // double size
        for (int x = 0; x < SYMBOL_WIDTH; x++) {
            if (pgm_read_byte(&bitMap[y * (SYMBOL_WIDTH / 8) + x / 8]) & (0x80 >> (x % 8))) {
                display.fillRect(display.width() - (SYMBOL_WIDTH - x) * 2, y * 2, 2, 2, GxEPD_BLACK);
            }
        }
    }
}

void drawScreen(const String& header, const String* const lines[], int size, bool mainScreen) {
    String text = header;
    for (int i = 0; i < size; i++) text += "\n" + *lines[i];
    if (text == shownText) return;
    if (mainScreen && shownMainScreen && millis() - shownTime < MAIN_SCREEN_TIME) return;

    display.fillScreen(GxEPD_WHITE);
    display.setFont();
    display.setTextSize(3);
    display.setCursor(0, 4);
    display.print(header);
    display.setTextSize(1);
    display.fillRect(0, 34, display.width(), 3, GxEPD_BLACK);
    int y = FIRST_LINE_Y;
    for (int i = 0; i < size; i++) y = drawLine(*lines[i], y);
    if (mainScreen && Config.display.showSymbol) drawSymbol();

    const bool fullRefresh = shownText.isEmpty() || (mainScreen && fastRefreshes >= FULL_REFRESH_EVERY);
    display.display(!fullRefresh);
    display.powerOff();                 // the panel must not stay powered between refreshes
    fastRefreshes   = fullRefresh ? 0 : fastRefreshes + 1;
    shownText       = text;
    shownMainScreen = mainScreen;
    shownTime       = millis();
}

void displayShow(const String& header, const String& line1, const String& line2, int wait) {
    const String* const lines[] = {&line1, &line2};
    drawScreen(header, lines, 2, false);
    delay(wait);
}

void displayShow(const String& header, const String& line1, const String& line2, const String& line3, const String& line4, const String& line5, int wait) {
    const String* const lines[] = {&line1, &line2, &line3, &line4, &line5};
    drawScreen(header, lines, 5, menuDisplay == 0 && wait == 0);
    delay(wait);
}

void startupScreen(uint8_t index, const String& version) {
    displayShow(" LoRa APRS", "      (TRACKER)", "    LoRa Freq [F" + String(index + 1) + "]", "", "", "  CE2RXU  " + version, 4000);
    logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "Main", "RichonGuzman (CE2RXU) --> LoRa APRS Tracker/Station");
    logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "Main", "Version: %s", version);
}

#endif
