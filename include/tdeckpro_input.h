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

#ifndef TDECKPRO_INPUT_H_
#define TDECKPRO_INPUT_H_

#include <Arduino.h>

#define KEY_BACKSPACE   '\b'
#define KEY_ENTER       '\r'


// Keyboard (TCA8418) and touch (CST3530 or CST328) of the T-Deck Pro
namespace TDeckPro_Input {

    void        setup();
    void        poll();                             // reads both chips. Also called while the e-paper refreshes, so nothing is lost
    bool        readKey(char& key);                 // next key, with shift/sym already applied
    bool        readTap(int16_t& x, int16_t& y);    // new touch, in pixels of the display
    void        discard(bool keysToo);              // what is waiting to be read
    const char* modifier();                         // modifier waiting for the next key: "shift", "sym", "alt" or ""
    uint32_t    lastActivity();                     // millis() of the last key or touch
    void        allowLight(bool allowed);           // keyboard light, off while the screen sleeps
    bool        fingerOnDisplay();                  // asks the touch chip for a moment
    void        touchOff();                         // before power off
    const char* touchChip();
    bool        keyboardFound();

}

#endif
