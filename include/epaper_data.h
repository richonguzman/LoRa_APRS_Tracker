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

#ifndef EPAPER_DATA_H_
#define EPAPER_DATA_H_

#include <APRSPacketLib.h>
#include <Arduino.h>
#include <vector>

#define HEARD_STATIONS_MAX  10
#define GPS_READ_INTERVAL   30000       // between GPS reads while the board sleeps


// Heard stations, reports, Winlink and extras: same data for the screens of the T5S3 E-Paper and the T-Deck Pro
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

struct Mail {                       // mail being written: it is sent when it is complete
    int     replyTo;                // mail number, 0 = new mail
    String  addressee;
    String  subject;
    std::vector<String> lines;
};

extern std::vector<HeardStation> heardStations;     // newest first
extern uint32_t heardCounter;                       // they change with every packet or answer, to know when to redraw
extern Report   reports[REPORT_COUNT];
extern uint32_t reportCounter;
extern Mail     mail;


namespace EPAPER_Data {

    String      lastTxLabel();                          // clock (UTC) of the last Tx and how long ago it was
    uint32_t    nextGpsReadTime(uint32_t lastRead);     // while the board sleeps
    void        addStation(const APRSPacket& packet);
    String      elapsed(uint32_t since);
    String      heardAgo(const HeardStation& station);
    String      distanceTo(const HeardStation& station);
    String      courseTo(const HeardStation& station);
    const char* miceName(const String& code);
    String      packetType(const APRSPacket& packet);

    bool        botBusy();                          // waiting for an answer from 9M2PJU-4
    void        botRequested(uint8_t type);
    String      requestReport(uint8_t type);        // returns why it was not requested, empty = requested
    String      reportState(const Report& report);
    void        weatherAnswer(const String& place, const String& summary, const String& temperature, const String& pressure, const String& humidity, const String& wind);
    void        messageAnswer(const String& sender, const String& message);

    void        winlinkCommand(const String& command);
    void        closeWinlinkSession();              // only here: nothing is sent
    bool        winlinkPasswordSet();
    void        loadSavedMails();
    bool        validAddress(const String& value);
    bool        addMailLine(const String& line);    // false = already in the mail
    void        sendWrittenMail();

    String      commentBeaconPacket(const String& comment);

}

#endif
