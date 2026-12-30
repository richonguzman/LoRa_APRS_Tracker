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

#ifdef HAS_EPAPER

#include <TinyGPS++.h>
#include "epaper_data.h"
#include "configuration.h"
#include "msg_utils.h"
#include "TimeLib.h"
#include "utils.h"

#define REPORT_WAIT_TIME    (2 * 60 * 1000)     // after this "No answer" is shown
#define REPORT_LATE_TIME    (10 * 60 * 1000)    // and until this a late answer is still accepted

extern TinyGPSPlus          gps;
extern Configuration        Config;
extern Beacon               *currentBeacon;
extern bool                 sendStandingUpdate;
extern uint8_t              winlinkStatus;
extern bool                 sendUpdate;
extern uint32_t             lastTxTime;
extern uint32_t             lastChallengeTime;
extern std::vector<String>  loadedWLNKMails;

std::vector<HeardStation> heardStations;
uint32_t        heardCounter        = 0;

Report reports[REPORT_COUNT] = {
    {"Weather",                 "APRSINFO",     "wrl",          false, 0, 0, {}},
    {"Nearest hospital",        "9M2PJU-4",     "hospital",     false, 0, 0, {}},
    {"Nearest police",          "9M2PJU-4",     "police",       false, 0, 0, {}},
    {"Nearest fire station",    "9M2PJU-4",     "fire_station", false, 0, 0, {}}
};
uint32_t        reportCounter       = 0;
uint8_t         botRequest          = REPORT_NONE;      // the 9M2PJU-4 answers do not say what they answer: one request at a time
uint32_t        botRequestTime      = 0;
bool            botAnswered         = true;
Mail            mail;


namespace EPAPER_Data {

    // ------------------------------------------------------------ last Tx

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

    // ------------------------------------------------------------ sleep

    uint32_t nextGpsReadTime(uint32_t lastRead) {
        if (!currentBeacon->smartBeaconActive && !sendUpdate && gps.location.isValid()) {      // fixed beacon: nothing to check until it is time to send it
            const uint32_t beaconTime = lastTxTime + Config.nonSmartBeaconRate * 60 * 1000 + 20;
            if ((int32_t)(beaconTime - millis()) > 0) return beaconTime;
        }
        return lastRead + GPS_READ_INTERVAL;
    }

    // ------------------------------------------------------------ heard stations

    void addStation(const APRSPacket& packet) {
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

    // ------------------------------------------------------------ reports

    bool botBusy() {
        return !botAnswered && millis() - botRequestTime < REPORT_WAIT_TIME;
    }

    void botRequested(uint8_t type) {
        botRequest      = type;
        botRequestTime  = millis();
        botAnswered     = false;
    }

    void weatherAnswer(const String& place, const String& summary, const String& temperature, const String& pressure, const String& humidity, const String& wind) {
        Report& report      = reports[REPORT_WEATHER];
        report.waiting      = false;
        report.answerTime   = millis();
        report.lines        = {place, summary, "Temperature: " + temperature, "Pressure: " + pressure, "Humidity: " + humidity, "Wind: " + wind};
        reportCounter++;
        MSG_Utils::saveNewMessage(0, report.service, "WX " + place + ": " + summary + ", " + temperature + ", " + pressure + ", " + humidity + ", wind " + wind);
    }

    void messageAnswer(const String& sender, const String& message) {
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

    String requestReport(uint8_t type) {
        Report& report = reports[type];
        if (report.waiting && millis() - report.requestTime < REPORT_WAIT_TIME) {
            return "Already requested, waiting for the answer";
        }
        if (type != REPORT_WEATHER) {
            if (botBusy()) {
                return "Wait for the previous answer from 9M2PJU-4";
            }
            botRequested(type);
        }
        report.waiting      = true;
        report.requestTime  = millis();
        MSG_Utils::addToOutputBuffer(0, report.service, report.query);
        return "";
    }

    // ------------------------------------------------------------ winlink

    void winlinkCommand(const String& command) {
        String cleaned = command;
        cleaned.replace("{", "(");              // "{" starts the ack number
        MSG_Utils::addToOutputBuffer(1, "WLNK-1", cleaned);
    }

    void loadSavedMails() {
        loadedWLNKMails.clear();
        if (MSG_Utils::getNumWLNKMails() > 0) MSG_Utils::loadMessagesFromMemory(1);
    }

    void closeWinlinkSession() {
        MSG_Utils::cancelMessagesTo("WLNK-1");
        lastChallengeTime   = 0;            // if not, the next login would repeat the old answer
        winlinkStatus       = 0;
    }

    bool winlinkPasswordSet() {
        const String& password = Config.winlink.password;
        return password != "" && password != "NOPASS" && password != "ABCDEF";      // default values
    }

    bool validAddress(const String& value) {
        for (size_t i = 0; i < value.length(); i++) {
            char c = value[i];
            if (!isalnum(c) && c != '-' && c != '.' && c != '@' && c != '_') return false;
        }
        return value.length() > 0;
    }

    bool addMailLine(const String& line) {
        for (const String& previous : mail.lines) if (previous == line) return false;       // the output buffer discards repeated texts
        mail.lines.push_back(line);
        return true;
    }

    void sendWrittenMail() {
        winlinkCommand(mail.replyTo > 0 ? "Y" + String(mail.replyTo) : "SP " + mail.addressee + " " + mail.subject);
        for (const String& line : mail.lines) winlinkCommand(line);
        winlinkCommand("/EX");
        mail = {0, "", "", {}};
    }

    // ------------------------------------------------------------ extras

    String commentBeaconPacket(const String& comment) {
        return APRSPacketLib::generateBase91GPSBeaconPacket(currentBeacon->callsign, "APLRT1", Config.path, currentBeacon->overlay, APRSPacketLib::encodeGPSIntoBase91(gps.location.lat(), gps.location.lng(), gps.course.deg(), gps.speed.knots(), currentBeacon->symbol, Config.sendAltitude, gps.altitude.feet(), sendStandingUpdate, currentBeacon->ambiguityLevel)) + comment;
    }

}

#endif
