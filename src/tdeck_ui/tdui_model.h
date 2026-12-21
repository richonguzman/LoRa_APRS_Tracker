/* T-Deck Plus UI - data model and host interface.
 * The firmware bridge (or the simulator) fills TdModel and implements TdHost.
 * The UI never calls radio/GPS/config code directly: everything goes through TdHost.
 * GPL-3.0-or-later.
 */
#ifndef TDUI_MODEL_H_
#define TDUI_MODEL_H_

#include <stdint.h>

#define TD_MAX_STATIONS     16
#define TD_MAX_MSGS         32
#define TD_MAX_NOTIF        20
#define TD_MAX_PROFILES     3       // upstream ships 3 beacon profiles in tracker_conf.json
#define TD_MSG_LEN          67      // APRS message text limit
#define TD_MAX_SHORTCUTS    32      // quick messages (fixed RAM, no heap: 32 x 98 bytes)

struct TdStation {
    char        call[10];
    char        comment[44];
    int32_t     distM;          // < 0: unknown
    int16_t     bearing;        // degrees, < 0: unknown
    uint32_t    heardAtS;       // uptime seconds
    int16_t     rssi;
    int8_t      snr;
    char        symTable;       // '/', '\\' or overlay character; 0 = unknown
    char        symCode;        // APRS symbol code, e.g. '>'; 0 = unknown
    bool        used;
};

enum TdMsgState : uint8_t { TDM_RECEIVED = 0, TDM_SENDING = 1, TDM_SENT = 2, TDM_ACKED = 3, TDM_FAILED = 4 };

struct TdMessage {
    char        peer[10];
    char        text[TD_MSG_LEN + 1];
    uint32_t    atS;
    uint8_t     state;          // TdMsgState
    uint32_t    sentS;          // outgoing: when it first went out on air (0 = not yet)
    uint32_t    ackS;           // outgoing: when the other station confirmed it (0 = not yet)
    char        msgId[6];       // outgoing: the APRS message number it went out with ("" = unknown)
    bool        outgoing;
    bool        unread;
    bool        used;
};

enum TdNotifKind : uint8_t { TDN_MESSAGE = 0, TDN_STATION, TDN_BEACON, TDN_BATTERY, TDN_GPS, TDN_BT, TDN_INFO };

struct TdNotif {
    char        title[24];
    char        body[48];
    char        ref[10];        // callsign the notification is about (opens thread / station)
    uint32_t    atS;
    uint8_t     kind;
    bool        unread;
    bool        used;
};

// Settings shown in the Settings panel. Ones marked [cfg] map onto upstream's existing config;
// the rest are UI-only and the bridge keeps them in their own file (never in tracker_conf.json).
struct TdSettings {
    uint8_t     brightness;     // [cfg] 10..255 screen backlight
    uint8_t     screenTimeout;  // [cfg] index: 0 never, 1 30s, 2 1m, 3 2m, 4 5m  (ecoMode/timeout)
    bool        turn180;        // [cfg] applied after restart
    bool        imperial;       // UI: speed & distance in mph / miles (else km/h / km)
    uint8_t     kbLight;        // UI: 1 on, 2 auto (no off: auto is the low-power choice)
    uint8_t     kbLevel;        // UI: 30..255
    bool        kbFlashOnMsg;   // UI
    uint8_t     volume;         // UI: 0..10 (speaker)
    bool        soundMsg;       // [cfg] notification.messageRxBeep
    bool        soundTx;        // [cfg] notification.txBeep
    bool        soundStation;   // [cfg] notification.stationBeep
    bool        soundLowBatt;   // [cfg] notification.lowBatteryBeep
    bool        bluetooth;      // [cfg] bluetooth.active
    uint8_t     profile;        // [cfg] active beacon profile index (upstream myBeaconsIndex)
    uint8_t     theme;          // UI: preset index (Midnight, Daylight, Amber, Red night, Green, Graphite, Ocean, Violet, Sky)
    uint8_t     timeZone;       // UI: 0 UK (GMT/BST), 1 UTC
    uint8_t     lockView;       // UI: which lock screen widget is showing
    bool        altFeet;        // UI: altitude in feet (else metres)
    bool        tempF;          // UI: temperature in Fahrenheit (else Celsius)
    bool        digipeater;     // upstream digipeaterActive (runtime only: off again after a restart, as upstream)
    uint8_t     soundStyle;     // UI: message alert style (Chime, Soft, Marimba, Retro, Classic)
    uint8_t     styleStation;   // UI: station heard alert style
    uint8_t     styleTx;        // UI: beacon TX style
    uint8_t     styleLowBatt;   // UI: low battery style
    uint8_t     styleUi;        // UI: lock / unlock sounds style (5 = off)
    bool        msgPopup;       // UI: pop up new messages on Home, Msgs, Near and Alerts
    bool        lockMsg;        // UI: wake the lock screen briefly and show a new message there
};

// Voices the host can play (TdHost.tone)
enum TdVoice : uint8_t { TDV_BELL = 0, TDV_SINE, TDV_MARIMBA, TDV_PULSE, TDV_SQUARE };

// Colours are 0xRRGGBB. The UI derives lines, highlights, faint text etc. from these.
const uint8_t TD_DEFAULT_THEME = 8;   // "Sky" (preset index in tdui_app.cpp)

struct TdTheme {
    bool        valid;          // false: use the preset in settings.theme
    uint8_t     preset;         // preset it started from (0..N)
    uint32_t    bg, bg2;        // background, and the bottom colour when gradient is on
    uint32_t    bar;            // status bar and tab bar
    uint32_t    card;
    uint32_t    accent;
    uint32_t    text, dim;      // main and secondary text
    uint32_t    ok, warn, bad;  // status colours (from the preset)
    bool        gradient;       // vertical background gradient bg -> bg2
    uint8_t     radius;         // corner radius 0..14
    bool        outline;        // thin outline round cards
};

enum TdSettingId : uint8_t {
    TDS_BRIGHTNESS = 0, TDS_TIMEOUT, TDS_TURN180, TDS_UNITS,
    TDS_KBLIGHT, TDS_KBLEVEL, TDS_KBFLASH,
    TDS_VOLUME, TDS_SOUND_MSG, TDS_SOUND_TX, TDS_SOUND_STATION, TDS_SOUND_LOWBATT,
    TDS_BLUETOOTH, TDS_PROFILE, TDS_THEME, TDS_TIMEZONE, TDS_LOCKVIEW,
    TDS_ALTUNIT, TDS_TEMPUNIT, TDS_DIGI, TDS_SOUNDSTYLE, TDS_STYLE_STATION, TDS_STYLE_TX, TDS_STYLE_LOWBATT, TDS_STYLE_UI,
    TDS_MSG_POPUP, TDS_LOCK_MSG,
    TDS_COUNT
};

// A quick message. Picking it opens the conversation with the text filled in (it never sends by itself).
// Text may hold variables like {POS} {LOC} {ALT} {SPD} {BATT} {TIME}: filled in when picked (see tdui_app.cpp VARS).
struct TdShortcut {
    char        label[20];
    char        to[10];
    char        text[TD_MSG_LEN + 1];
};

// One upstream beacon profile (Config.beacons[i]), same fields as the web config page.
struct TdProfile {
    char        callsign[10];
    char        label[16];          // profileLabel
    char        symbol;             // APRS symbol code, e.g. '['
    char        overlay;            // '/' primary table, '\' alternate, or an overlay character
    char        micE[8];
    char        comment[44];
    char        status[44];
    bool        smartBeacon;        // smartBeaconActive
    uint8_t     smartSetting;       // smartBeaconSetting: 0 runner, 1 bike, 2 car
    bool        gpsEco;             // gpsEcoMode
};

// Upstream Config fields that used to need the web setup page. Same names, units and limits as that page;
// the bridge copies them to/from Config and saves with Config.writeFile() (tracker_conf.json, as the web page does).
struct TdAprs {
    char        path[24];           // Config.path, e.g. "WIDE1-1" (empty = no path)
    uint16_t    commentEvery;       // sendCommentAfterXBeacons
    uint16_t    fixedRateMin;       // nonSmartBeaconRate (5+ min)
    uint16_t    standingMin;        // standingUpdateTime (15+ min)
    bool        sendAltitude;       // sendAltitude
    uint16_t    rememberMin;        // rememberStationTime: how long the Near list keeps a station
    bool        battSend;           // battery.sendVoltage
    bool        battTelemetry;      // battery.voltageAsTelemetry
    bool        battAlways;         // battery.sendVoltageAlways
    bool        battMonitor;        // battery.monitorVoltage
    uint16_t    battSleepMv;        // battery.sleepVoltage x 1000 (2500..3700)
    bool        telActive;          // telemetry.active (sensor fitted)
    bool        telSend;            // telemetry.sendTelemetry
    int16_t     tempCorrTenths;     // telemetry.temperatureCorrection x 10 (-50..50)
    char        winlinkPass[16];    // winlink.password ("NOPASS" = not set)
    bool        btKiss;             // bluetooth.useKISS (true = KISS, false = TNC2). useBLE is fixed true on the ESP32-S3
    bool        btNmea;             // bluetooth.sendNMEA
    char        btName[20];         // bluetooth.deviceName
};

struct TdModel {
    // identity / radio
    char        callsign[12];               // active profile's callsign
    TdProfile   profiles[TD_MAX_PROFILES];
    uint8_t     nProfiles;
    uint32_t    radioFreqHz;                // active LoRa settings (upstream loraTypes[loraIndex])
    uint8_t     radioSf, radioCr;           // SF 7..12, CR denominator 5..8 (4/5..4/8)
    uint32_t    radioBwHz;
    int8_t      radioPower;
    char        email[48];                  // upstream Config.email
    char        version[20];

    // GPS
    bool        gpsFix;
    bool        txActive;       // the radio is transmitting right now (any packet)
    uint8_t     sats;
    double      lat, lon;
    float       altM, speedKmh, courseDeg;

    // time (UTC from GPS)
    bool        timeValid;
    uint8_t     hh, mm, ss;
    uint16_t    year;
    uint8_t     month, day;                 // UTC date, 1-based

    // optional weather sensor (only used by the {TEMP} {HUM} {PRES} message variables)
    bool        wxValid;
    float       tempC, humidity, pressureHpa;

    // power / links
    bool        hasBattery;
    uint8_t     battPct;
    float       battV;
    bool        charging;
    bool        btConnected;
    bool        wifiOn;

    // beaconing
    uint32_t    lastBeaconS;                // uptime seconds of last TX, 0 = never
    int32_t     nextBeaconS;                // seconds until the next beacon, < 0 unknown
    int32_t     beaconIntervalS;            // current interval (for the countdown ring), <= 0 unknown
    bool        smartBeacon;
    uint16_t    rxCount, txCount;

    TdStation   stations[TD_MAX_STATIONS];
    TdMessage   msgs[TD_MAX_MSGS];
    TdNotif     notifs[TD_MAX_NOTIF];

    TdShortcut  shortcuts[TD_MAX_SHORTCUTS];
    uint8_t     nShortcuts;
    TdSettings  settings;
    TdTheme     theme;
    TdAprs      aprs;
};

// Implemented by the firmware bridge or the simulator. Every pointer may be null.
struct TdHost {
    uint32_t    (*millis)();
    void        (*sendBeacon)();
    bool        (*sendMessage)(const char* to, const char* text);
    void        (*settingChanged)(const TdSettings* s, uint8_t id);
    void        (*tone)(uint16_t hz, uint16_t ms, uint8_t volume, uint8_t voice);  // non-blocking; voice = TdVoice
    void        (*kbBacklight)(uint8_t level);                       // 0 = off
    void        (*screenBacklight)(uint8_t level);                   // 0 = off
    void        (*setRadio)(uint32_t freqHz, uint8_t sf, uint8_t cr, uint32_t bwHz);  // only after a double confirmation
    void        (*shortcutsChanged)(const TdShortcut* list, uint8_t count);         // save the whole list
    void        (*profileChanged)(uint8_t index, const TdProfile* p);               // save Config.beacons[index]
    void        (*themeChanged)(const TdTheme* t);                                  // save the custom theme (UI file)
    void        (*startWebSetup)();
    void        (*aprsChanged)(const TdAprs* a, const char* email);   // copy to Config (+ Config.email), Config.writeFile()     // upstream 'Start WiFi AP': wifiAP.active = true, save, restart (after 2 confirmations)
    void        (*log)(const char* text);
};

#endif
