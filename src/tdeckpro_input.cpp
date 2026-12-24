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

#include <logger.h>
#include <Wire.h>
#include "tdeckpro_input.h"
#include "tdeckpro_board.h"
#include "bq_power.h"

#define TCA8418_ADDR            0x34
#define TOUCH_ADDR              0x1A        // same address in both touch chips

#define KEY_COUNT               35
#define KEY_ALT                 30
#define KEY_SHIFT_RIGHT         31
#define KEY_SYM                 32
#define KEY_SHIFT_LEFT          35
#define KEY_NUMBER_BACKSPACE    11

#define MOD_SHIFT               1
#define MOD_SYM                 2
#define MOD_ALT                 4

#define KEY_POP_GAP             2000        // us between reads of the key queue: faster than this the chip can stop detecting keys
#define KEY_QUEUE_SIZE          32
#define KEY_POLL_TIME           10
#define TOUCH_POLL_TIME         30
#define TOUCH_RELEASE_TIME      150         // without reports from the chip the finger is considered lifted
#define MODIFIER_TIMEOUT        3000        // a tapped modifier waits this long for its key
#define REPEAT_DELAY            500         // backspace held down
#define REPEAT_TIME             100
#define KEYBOARD_LIGHT_TIME     15000

extern logging::Logger  logger;

// normal, shift, sym. The number of the key is the one reported by the TCA8418, from 1
const char keyMap[KEY_COUNT][3] = {
    {'p', 'P', '@'}, {'o', 'O', '+'}, {'i', 'I', '-'}, {'u', 'U', '_'}, {'y', 'Y', ')'}, {'t', 'T', '('}, {'r', 'R', '3'}, {'e', 'E', '2'}, {'w', 'W', '1'}, {'q', 'Q', '#'},
    {KEY_BACKSPACE, KEY_BACKSPACE, KEY_BACKSPACE},
    {'l', 'L', '"'}, {'k', 'K', '\''}, {'j', 'J', ';'}, {'h', 'H', ':'}, {'g', 'G', '/'}, {'f', 'F', '6'}, {'d', 'D', '5'}, {'s', 'S', '4'}, {'a', 'A', '*'},
    {KEY_ENTER, KEY_ENTER, KEY_ENTER},
    {'$', '$', '$'}, {'m', 'M', '.'}, {'n', 'N', ','}, {'b', 'B', '!'}, {'v', 'V', '?'}, {'c', 'C', '9'}, {'x', 'X', '8'}, {'z', 'Z', '7'},
    {0, 0, 0},          // alt
    {0, 0, 0},          // right shift
    {0, 0, 0},          // sym
    {' ', ' ', ' '},
    {0, 0, '0'},        // microphone
    {0, 0, 0}           // left shift
};

bool        keypadFound         = false;
char        keyQueue[KEY_QUEUE_SIZE];
uint8_t     keyHead             = 0;
uint8_t     keyTail             = 0;
uint8_t     heldModifiers       = 0;
uint8_t     usedModifiers       = 0;        // held ones that already changed a key: releasing them doesn't latch
uint8_t     latchedModifiers    = 0;        // tapped ones, only for the next key
uint32_t    latchTime           = 0;
bool        backspaceHeld       = false;
uint32_t    nextRepeat          = 0;
uint32_t    lastKeyPoll         = 0;
uint32_t    lastKeyPop          = 0;
bool        keyboardLight       = false;    // alt + B
uint32_t    keyboardLightTime   = 0;

enum TouchChip {TOUCH_NONE, TOUCH_CST328, TOUCH_CST3530};
TouchChip   touchType           = TOUCH_NONE;
volatile bool touchInterrupt    = false;
bool        fingerDown          = false;
uint32_t    lastTouchPoll       = 0;
uint32_t    lastTouchReport     = 0;
bool        tapPending          = false;
int16_t     tapX                = 0;
int16_t     tapY                = 0;
uint32_t    activityTime        = 0;

void IRAM_ATTR onTouchInterrupt() {
    touchInterrupt = true;
}


namespace TDeckPro_Input {

    // ---------------------------------------------------------------- keyboard

    bool setupKeypad() {
        bool ok = TDeckPro_Board::deviceFound(TCA8418_ADDR);
        ok = ok && BQ_Power::writeReg8(TCA8418_ADDR, 0x1D, 0x0F);           // KP_GPIO1: 4 rows
        ok = ok && BQ_Power::writeReg8(TCA8418_ADDR, 0x1E, 0xFF);           // KP_GPIO2-3: 10 columns
        ok = ok && BQ_Power::writeReg8(TCA8418_ADDR, 0x1F, 0x03);
        for (uint8_t reg = 0x29; reg <= 0x2B; reg++) ok = ok && BQ_Power::writeReg8(TCA8418_ADDR, reg, 0x00);     // debounce on
        ok = ok && BQ_Power::writeReg8(TCA8418_ADDR, 0x01, 0x01);           // CFG: interrupt with key events
        uint8_t event = 1;
        for (int i = 0; i < 10 && ok && event != 0; i++) {                  // keys pressed before the start
            ok = BQ_Power::readReg(TCA8418_ADDR, 0x04, &event, 1);
            delay(2);
        }
        return ok && BQ_Power::writeReg8(TCA8418_ADDR, 0x02, 0x1F);         // INT_STAT: clear
    }

    void queueKey(char key) {
        const uint8_t next = (keyHead + 1) % KEY_QUEUE_SIZE;
        if (next == keyTail) return;
        keyQueue[keyHead] = key;
        keyHead = next;
    }

    uint8_t modifierOf(uint8_t number) {
        switch (number) {
            case KEY_SHIFT_LEFT:
            case KEY_SHIFT_RIGHT:   return MOD_SHIFT;
            case KEY_SYM:           return MOD_SYM;
            case KEY_ALT:           return MOD_ALT;
            default:                return 0;
        }
    }

    void setKeyboardLight(bool on) {
        digitalWrite(KEYBOARD_LED, on ? HIGH : LOW);
        keyboardLightTime = on ? max(1UL, millis()) : 0;
    }

    void keyPressed(uint8_t number) {
        activityTime = millis();
        if (keyboardLight) setKeyboardLight(true);
        const uint8_t modifier = modifierOf(number);
        backspaceHeld = number == KEY_NUMBER_BACKSPACE;
        nextRepeat = millis() + REPEAT_DELAY;
        if (modifier != 0) {
            heldModifiers |= modifier;
            usedModifiers &= ~modifier;
            return;
        }
        const uint8_t modifiers = heldModifiers | latchedModifiers;
        usedModifiers |= heldModifiers;
        latchedModifiers = 0;
        if (modifiers & MOD_ALT) {
            if (keyMap[number - 1][0] == 'b') {
                keyboardLight = !keyboardLight;
                setKeyboardLight(keyboardLight);
            }
            return;
        }
        const char key = keyMap[number - 1][modifiers & MOD_SYM ? 2 : modifiers & MOD_SHIFT ? 1 : 0];
        if (key != 0) queueKey(key);
    }

    void keyReleased(uint8_t number) {
        if (number == KEY_NUMBER_BACKSPACE) backspaceHeld = false;
        const uint8_t modifier = modifierOf(number);
        if (modifier == 0 || !(heldModifiers & modifier)) return;
        if (!(usedModifiers & modifier)) {          // only tapped: for the next key, tapped again: cancelled
            latchedModifiers ^= modifier;
            latchTime = millis();
        }
        heldModifiers &= ~modifier;
        usedModifiers &= ~modifier;
    }

    void pollKeypad() {
        if (latchedModifiers != 0 && millis() - latchTime > MODIFIER_TIMEOUT) latchedModifiers = 0;
        if (keyboardLightTime != 0 && millis() - keyboardLightTime > KEYBOARD_LIGHT_TIME) setKeyboardLight(false);
        if (millis() - lastKeyPoll < KEY_POLL_TIME) return;
        lastKeyPoll = millis();

        if (digitalRead(KEYBOARD_INT) == LOW) {
            uint8_t count = 0;
            if (!BQ_Power::readReg(TCA8418_ADDR, 0x03, &count, 1)) return;
            for (count &= 0x0F; count > 0; count--) {
                const uint32_t sinceLast = micros() - lastKeyPop;
                if (sinceLast < KEY_POP_GAP) delayMicroseconds(KEY_POP_GAP - sinceLast);
                uint8_t event = 0;
                const bool ok = BQ_Power::readReg(TCA8418_ADDR, 0x04, &event, 1);
                lastKeyPop = micros();
                const uint8_t number = event & 0x7F;
                if (!ok || number == 0 || number > KEY_COUNT) continue;
                if (event & 0x80) {
                    keyPressed(number);
                } else {
                    keyReleased(number);
                }
            }
            BQ_Power::writeReg8(TCA8418_ADDR, 0x02, 0x1F);      // the interrupt stays low if there are more events
        }
        if (backspaceHeld && static_cast<int32_t>(millis() - nextRepeat) >= 0) {
            queueKey(KEY_BACKSPACE);
            nextRepeat = millis() + REPEAT_TIME;
        }
    }

    // ---------------------------------------------------------------- touch

    bool touchWrite(const uint8_t* data, size_t length) {
        Wire.beginTransmission(TOUCH_ADDR);
        Wire.write(data, length);
        return Wire.endTransmission() == 0;
    }

    bool touchRead(const uint8_t* command, size_t commandLength, uint8_t* data, size_t length) {
        if (!touchWrite(command, commandLength)) return false;
        if (Wire.requestFrom(static_cast<uint8_t>(TOUCH_ADDR), static_cast<uint8_t>(length)) != length) return false;
        for (size_t i = 0; i < length; i++) data[i] = Wire.read();
        return true;
    }

    void resetTouch() {
        const uint8_t pin = TDeckPro_Board::isV11() ? TOUCH_RST_V11 : TOUCH_RST_V10;
        pinMode(pin, OUTPUT);
        digitalWrite(pin, LOW);
        delay(20);
        digitalWrite(pin, HIGH);
        delay(80);
    }

    TouchChip identifyTouch() {
        if (!TDeckPro_Board::deviceFound(TOUCH_ADDR)) return TOUCH_NONE;
        const uint8_t info3530[]    = {0xD0, 0x03, 0x00, 0x00};
        const uint8_t awake3530[]   = {0xD0, 0x00, 0x04, 0x00};
        uint8_t data[7];
        for (int i = 0; i < 3; i++) {
            if (touchRead(info3530, 4, data, 7) && data[2] == 0xCA && data[3] == 0xCA) return TOUCH_CST3530;
            touchWrite(awake3530, 4);
            delay(20);
        }
        resetTouch();                       // the commands of the other chip are not for this one
        const uint8_t debugMode[]   = {0xD1, 0x01};
        const uint8_t checksum[]    = {0xD1, 0xFC};
        const uint8_t normalMode[]  = {0xD1, 0x09};
        touchWrite(debugMode, 2);
        delay(10);
        const bool read = touchRead(checksum, 2, data, 4);
        touchWrite(normalMode, 2);
        if (read && ((data[2] == 0xCA && data[3] == 0xCA) || (data[0] == 0xCA && data[1] == 0xCA))) return TOUCH_CST328;
        logger.log(logging::LoggerLevel::LOGGER_LEVEL_WARN, "Touch", "Unknown chip, used as CST328 (%02X %02X %02X %02X)", data[0], data[1], data[2], data[3]);
        return TOUCH_CST328;
    }

    // returns false without a new report. down: finger on the display
    bool readReport(bool& down, int16_t& x, int16_t& y) {
        uint8_t data[9];
        if (touchType == TOUCH_CST3530) {
            const uint8_t report[]  = {0xD0, 0x07, 0x00, 0x00};
            const uint8_t done[]    = {0xD0, 0x00, 0x02, 0xAB};
            if (!touchRead(report, 4, data, 9)) return false;
            touchWrite(done, 4);
            if (data[2] != 0xFF) return false;
            down    = (data[3] & 0x0F) > 0 && (data[8] >> 4) != 0;
            x       = data[4] | ((data[7] & 0x0F) << 8);
            y       = data[5] | ((data[7] & 0xF0) << 4);
            return true;
        }
        const uint8_t report[]  = {0xD0, 0x00};
        const uint8_t done[]    = {0xD0, 0x00, 0xAB};
        if (!touchRead(report, 2, data, 7)) return false;
        touchWrite(done, 3);
        if (data[6] != 0xAB || data[0] == 0xAB) return false;
        down    = (data[5] & 0x7F) > 0 && (data[0] & 0x0F) == 0x06;
        x       = (data[1] << 4) | (data[3] >> 4);
        y       = (data[2] << 4) | (data[3] & 0x0F);
        return true;
    }

    void pollTouch() {
        if (touchType == TOUCH_NONE || millis() - lastTouchPoll < TOUCH_POLL_TIME) return;
        // the CST3530 sleeps by itself and must not be asked while idle
        if (touchType == TOUCH_CST3530 && !touchInterrupt && !fingerDown) return;
        lastTouchPoll   = millis();
        touchInterrupt  = false;
        bool down = false;
        int16_t x = 0, y = 0;
        if (readReport(down, x, y)) {
            lastTouchReport = millis();
            if (down) activityTime = millis();
            if (down && !fingerDown) {
                tapX        = constrain(x, 0, 239);
                tapY        = constrain(y, 0, 319);
                tapPending  = true;
            }
            fingerDown = down;
        } else if (fingerDown && millis() - lastTouchReport > TOUCH_RELEASE_TIME) {
            fingerDown = false;
        }
    }

    // ----------------------------------------------------------------

    void setup() {
        pinMode(KEYBOARD_INT, INPUT_PULLUP);
        pinMode(KEYBOARD_LED, OUTPUT);
        setKeyboardLight(false);
        keypadFound = setupKeypad();
        logger.log(keypadFound ? logging::LoggerLevel::LOGGER_LEVEL_INFO : logging::LoggerLevel::LOGGER_LEVEL_ERROR, "Keyboard", keypadFound ? "Ready" : "Not working");

        pinMode(TOUCH_INT_PIN, INPUT);
        resetTouch();
        touchType = identifyTouch();
        logger.log(touchType == TOUCH_NONE ? logging::LoggerLevel::LOGGER_LEVEL_ERROR : logging::LoggerLevel::LOGGER_LEVEL_INFO, "Touch", "Chip: %s", touchChip());
        if (touchType == TOUCH_CST3530) attachInterrupt(digitalPinToInterrupt(TOUCH_INT_PIN), onTouchInterrupt, FALLING);
    }

    void poll() {
        if (keypadFound) pollKeypad();
        pollTouch();
    }

    bool readKey(char& key) {
        if (keyHead == keyTail) return false;
        key = keyQueue[keyTail];
        keyTail = (keyTail + 1) % KEY_QUEUE_SIZE;
        return true;
    }

    bool readTap(int16_t& x, int16_t& y) {
        if (!tapPending) return false;
        tapPending = false;
        x = tapX;
        y = tapY;
        return true;
    }

    void discard(bool keysToo) {
        tapPending = false;
        if (keysToo) keyTail = keyHead;
    }

    const char* modifier() {
        if (latchedModifiers & MOD_ALT)     return "alt";
        if (latchedModifiers & MOD_SYM)     return "sym";
        if (latchedModifiers & MOD_SHIFT)   return "shift";
        return "";
    }

    uint32_t lastActivity() {
        return activityTime;
    }

    void allowLight(bool allowed) {
        setKeyboardLight(allowed && keyboardLight);
    }

    bool fingerOnDisplay() {
        if (touchType == TOUCH_NONE) return false;
        for (int i = 0; i < 8; i++) {
            bool down = false;
            int16_t x, y;
            if (readReport(down, x, y) && down) return true;
            delay(10);
        }
        return false;
    }

    void touchOff() {
        const uint8_t off3530[] = {0xD0, 0x00, 0x22, 0xAB};
        const uint8_t off328[]  = {0xD1, 0x05};
        if (touchType == TOUCH_CST3530) touchWrite(off3530, 4);
        if (touchType == TOUCH_CST328)  touchWrite(off328, 2);
    }

    const char* touchChip() {
        return touchType == TOUCH_CST3530 ? "CST3530" : touchType == TOUCH_CST328 ? "CST328" : "not found";
    }

    bool keyboardFound() {
        return keypadFound;
    }

}

#endif
