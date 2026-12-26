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

#ifndef EPAPER_UI_H_
#define EPAPER_UI_H_

#include <APRSPacketLib.h>
#include <Arduino.h>


namespace EPAPER_UI {

    void begin();                       // panel + touch, called from displaySetup()
    void start();                       // end of setup(): from here the launcher replaces the boot messages
    void loop();
    void sleepIfPossible();             // last call of the main loop
    void stationHeard(const APRSPacket& packet);     // every packet from another station
    void messageReceived(const String& sender, const String& message);      // messages for us, to complete the reports
    void weatherReceived(const String& place, const String& summary, const String& temperature, const String& pressure, const String& humidity, const String& wind);
    void showPoweredOff(const char* button);        // the one that starts the board again
    void toastNow(const String& value); // drawn at once: for what keeps the main loop busy
    void webConfigScreen(const String& network, const String& password, const String& address);     // T-Deck Pro
    bool leaveWebConfig();              // T-Deck Pro: a key was pressed, the configuration goes on in the screen

}

#endif
