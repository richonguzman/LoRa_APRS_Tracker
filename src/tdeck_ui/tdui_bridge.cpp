/* T-Deck Plus UI - firmware bridge. See tdui_bridge.h.
 *
 * Pins: nothing here picks a pin number. Everything comes from board_pinout.h / the env's TFT_* flags:
 *   screen      TFT_eSPI sprite created by upstream displaySetup(), backlight TFT_BL (42)
 *   touch       upstream's GT911 TouchLib object (I2C SDA 18 / SCL 8, address found by upstream)
 *   keyboard    upstream's keyboardAddress (0x55) on the same I2C bus; backlight command 0x01
 *   trackball   JOYSTICK_UP/DOWN/LEFT/RIGHT (3/15/1/2), centre BUTTON_PIN (0), already INPUT_PULLUP
 *   speaker     DAC_I2S_BCK 7, DAC_I2S_WS 5, DAC_I2S_DOUT 6 on SPK_I2S_PORT (I2S_NUM_0), output only
 * Never touched: BATTERY_PIN 4 (read by upstream), RADIO_BUSY 13, BOARD_POWERON 10, PTT / LED / buzzer pins.
 * GPL-3.0-or-later.
 */
#if defined(TTGO_T_DECK_PLUS) && defined(TDECK_UI)

#include <Arduino.h>
#include <Wire.h>
#include <SPIFFS.h>
#include <TFT_eSPI.h>
#define TOUCH_MODULES_GT911
#include <TouchLib.h>
#include <TinyGPS++.h>
#include <APRSPacketLib.h>
#include <driver/i2s.h>
#include "configuration.h"
#include "station_utils.h"
#include "battery_utils.h"
#include "winlink_utils.h"
#include "board_pinout.h"
#include "msg_utils.h"
#include "tdui_app.h"
#include "tdui_bridge.h"

extern Configuration    Config;
extern TFT_eSprite      sprite;
extern TFT_eSPI         tft;
extern TouchLib         touch;
extern TinyGPSPlus      gps;
extern APRSPacket       lastReceivedPacket;
extern Beacon           *currentBeacon;
extern uint8_t          myBeaconsIndex;
extern uint8_t          loraIndex;
extern uint8_t          keyboardAddress;
extern uint8_t          touchModuleAddress;
extern uint8_t          screenBrightness;
extern bool             sendUpdate;
extern bool             statusUpdate;
extern bool             digipeaterActive;
extern bool             bluetoothConnected;
extern bool             smartBeaconActive;
extern uint32_t         lastTxTime;
extern uint32_t         txInterval;
extern String           versionNumber;

namespace {

TdModel     M;
TdGfx       gfx;
bool        uiActive    = false;
bool        booted      = false;
uint8_t     bootPct     = 5;

// ------------------------------------------------------------------ UI-only settings file
// Kept apart from tracker_conf.json so a firmware update never changes upstream's config format.
const char*     UI_FILE     = "/tdeck_ui.bin";
const uint32_t  UI_MAGIC_V1 = 0x54445549;       // "TDUI": first layout (21 setting bytes)
const uint32_t  UI_MAGIC_V2 = 0x32554454;       // "TDU2": 25 setting bytes
const uint32_t  UI_MAGIC    = 0x33554454;       // "TDU3": settings in a fixed 64-byte block with their length,
                                                //         so new settings never change the layout again
struct UiFile {
    uint32_t    magic;
    uint16_t    size;
    uint8_t     settingsLen;                    // bytes of TdSettings written; newer fields keep their defaults
    uint8_t     settings[64];
    TdTheme     theme;
    uint8_t     nShortcuts;
    TdShortcut  shortcuts[TD_MAX_SHORTCUTS];
};
static_assert(sizeof(TdSettings) <= 64, "TdSettings outgrew the UI file block");
struct UiFileV2 {                               // frozen: brightness .. styleUi
    uint32_t    magic;
    uint16_t    size;
    uint8_t     settings[25];
    TdTheme     theme;
    uint8_t     nShortcuts;
    TdShortcut  shortcuts[TD_MAX_SHORTCUTS];
};
struct UiFileV1 {                               // frozen: the layout written by the first device builds
    uint32_t    magic;
    uint16_t    size;
    uint8_t     settings[21];                   // brightness .. digipeater, then soundStyle (was padding)
    TdTheme     theme;
    uint8_t     nShortcuts;
    TdShortcut  shortcuts[TD_MAX_SHORTCUTS];
};
bool        uiSavePending   = false;
uint32_t    uiSaveAt        = 0;

void saveUiSoon();

bool loadUiFile() {
    File f = SPIFFS.open(UI_FILE, "r");
    if (!f) return false;
    static UiFile u;                             // the largest layout: older files fit in it
    static_assert(sizeof(UiFile) >= sizeof(UiFileV2) && sizeof(UiFile) >= sizeof(UiFileV1), "buffer");
    memset(&u, 0, sizeof(u));
    size_t got = f.read((uint8_t*)&u, sizeof(u));
    f.close();
    if (got == sizeof(UiFileV2) && u.magic == UI_MAGIC_V2 && u.size == sizeof(UiFileV2)) {
        static UiFileV2 v;                       // upgrade: settings bytes as they were, newer ones keep their defaults
        memcpy(&v, &u, sizeof(v));
        memcpy(&M.settings, v.settings, sizeof(v.settings));
        M.theme = v.theme;
        M.nShortcuts = v.nShortcuts > TD_MAX_SHORTCUTS ? TD_MAX_SHORTCUTS : v.nShortcuts;
        memcpy(M.shortcuts, v.shortcuts, sizeof(M.shortcuts));
        Serial.println("TDUI: UI settings file upgraded to v3");
        saveUiSoon();
        return true;
    }
    if (got == sizeof(UiFileV1) && u.magic == UI_MAGIC_V1 && u.size == sizeof(UiFileV1)) {
        static UiFileV1 v;                       // upgrade: same bytes, older layout
        memcpy(&v, &u, sizeof(v));
        memcpy(&M.settings, v.settings, sizeof(v.settings));
        uint8_t st = M.settings.soundStyle;      // one style for everything before: keep it for every alert
        M.settings.styleStation = M.settings.styleTx = M.settings.styleLowBatt = M.settings.styleUi = st;
        M.theme = v.theme;
        M.nShortcuts = v.nShortcuts > TD_MAX_SHORTCUTS ? TD_MAX_SHORTCUTS : v.nShortcuts;
        memcpy(M.shortcuts, v.shortcuts, sizeof(M.shortcuts));
        Serial.println("TDUI: UI settings file upgraded to v3");
        saveUiSoon();
        return true;
    }
    if (!(got == sizeof(u) && u.magic == UI_MAGIC && u.size == sizeof(u))) return false;
    memcpy(&M.settings, u.settings, u.settingsLen < sizeof(M.settings) ? u.settingsLen : sizeof(M.settings));
    M.theme = u.theme;
    M.nShortcuts = u.nShortcuts > TD_MAX_SHORTCUTS ? TD_MAX_SHORTCUTS : u.nShortcuts;
    memcpy(M.shortcuts, u.shortcuts, sizeof(M.shortcuts));
    return true;
}

void saveUiFile() {
    static UiFile u;
    u.magic = UI_MAGIC; u.size = sizeof(u);
    memset(u.settings, 0, sizeof(u.settings));
    u.settingsLen = sizeof(M.settings);
    memcpy(u.settings, &M.settings, sizeof(M.settings));
    u.theme = M.theme;
    u.nShortcuts = M.nShortcuts;
    memcpy(u.shortcuts, M.shortcuts, sizeof(u.shortcuts));
    File f = SPIFFS.open(UI_FILE, "w");
    if (!f) { Serial.println("TDUI: cannot write " + String(UI_FILE)); return; }
    f.write((const uint8_t*)&u, sizeof(u));
    f.close();
}

void saveUiSoon() { uiSavePending = true; uiSaveAt = millis() + 2000; }

void copyStr(char* d, const String& s, size_t cap) {
    size_t n = s.length() < cap - 1 ? s.length() : cap - 1;
    memcpy(d, s.c_str(), n);
    d[n] = 0;
}

// ------------------------------------------------------------------ speaker (I2S, output only)
const uint32_t  SND_RATE    = 16000;
bool            sndOk       = false;
bool            sndIdle     = true;
uint8_t         sndVoice    = TDV_BELL;
uint32_t        sndPhase    = 0, sndStep = 0;           // 32-bit phase accumulator
uint32_t        sndPos      = 0, sndLen = 0;            // samples
float           sndPeak     = 0, sndDecay = 1.0f, sndEnv = 0;
uint8_t         sndTail     = 0;                        // silent blocks still to send after a note
int16_t         sndSine[256];

void soundSetup() {
    i2s_config_t cfg = {};
    cfg.mode                    = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
    cfg.sample_rate             = SND_RATE;
    cfg.bits_per_sample         = I2S_BITS_PER_SAMPLE_16BIT;
    cfg.channel_format          = I2S_CHANNEL_FMT_RIGHT_LEFT;
    cfg.communication_format    = I2S_COMM_FORMAT_STAND_I2S;
    cfg.intr_alloc_flags        = 0;
    cfg.dma_buf_count           = 4;
    cfg.dma_buf_len             = 256;
    cfg.use_apll                = false;
    cfg.tx_desc_auto_clear      = true;
    i2s_pin_config_t pins = {};
    pins.mck_io_num     = I2S_PIN_NO_CHANGE;
    pins.bck_io_num     = DAC_I2S_BCK;
    pins.ws_io_num      = DAC_I2S_WS;
    pins.data_out_num   = DAC_I2S_DOUT;
    pins.data_in_num    = I2S_PIN_NO_CHANGE;
    sndOk = i2s_driver_install(SPK_I2S_PORT, &cfg, 0, nullptr) == ESP_OK && i2s_set_pin(SPK_I2S_PORT, &pins) == ESP_OK;
    if (sndOk) i2s_zero_dma_buffer(SPK_I2S_PORT);
    for (int i = 0; i < 256; i++) sndSine[i] = (int16_t)(sinf(i * 6.2831853f / 256.0f) * 32767.0f);
    Serial.println(sndOk ? "TDUI: speaker ready (I2S)" : "TDUI: speaker init failed");
}

void hTone(uint16_t hz, uint16_t ms, uint8_t volume, uint8_t voice) {
    if (!sndOk || !hz || !volume) return;
    if (volume > 10) volume = 10;
    sndVoice = voice;
    sndStep  = (uint32_t)(((uint64_t)hz << 32) / SND_RATE);
    sndPhase = 0;
    sndPos   = 0;
    sndLen   = (uint32_t)ms * (SND_RATE / 1000);
    // Square / pulse waves sound much louder than sines at the same peak: give them less.
    float full = (voice == TDV_SQUARE || voice == TDV_PULSE) ? 7000.0f : 13000.0f;
    sndPeak  = full * volume / 10.0f;
    // Bell and marimba ring down: time constant a third / a fifth of the note.
    float tau = (voice == TDV_BELL ? sndLen / 3.0f : voice == TDV_MARIMBA ? sndLen / 5.0f : 0.0f);
    sndDecay = tau > 0 ? expf(-1.0f / tau) : 1.0f;
    sndEnv   = 1.0f;
    sndTail  = 4;
    sndIdle  = false;
}

int16_t soundSample() {
    uint32_t ph = sndPhase;
    sndPhase += sndStep;
    float w;
    switch (sndVoice) {
        case TDV_BELL:      w = sndSine[ph >> 24] * (1.0f / 32767.0f) + 0.3f * sndSine[(ph << 1) >> 24] * (1.0f / 32767.0f); w *= 0.77f; break;
        case TDV_SINE:      w = sndSine[ph >> 24] * (1.0f / 32767.0f); break;
        case TDV_MARIMBA: { float t = (float)(ph >> 16) / 65536.0f; w = t < 0.5f ? 4.0f * t - 1.0f : 3.0f - 4.0f * t; break; }   // triangle
        case TDV_PULSE:     w = (ph >> 30) == 0 ? 1.0f : -0.33f; break;                       // 25 % duty
        default:            w = (ph >> 31) ? 1.0f : -1.0f; break;                             // square
    }
    // Envelope: 3 ms attack (8 ms for the soft sine), ring-down or hold, 6 ms release: no clicks.
    uint32_t att = sndVoice == TDV_SINE ? SND_RATE / 125 : SND_RATE / 333;
    uint32_t rel = SND_RATE / 166;
    float e = sndEnv;
    sndEnv *= sndDecay;
    if (sndPos < att) e *= (float)sndPos / att;
    if (sndPos + rel > sndLen) e *= (float)(sndLen - sndPos) / rel;
    sndPos++;
    return (int16_t)(w * e * sndPeak);
}

// Keeps the DMA fed without blocking: written only while there is room; a block that did not fit
// is kept and sent first next time. Ends with a few silent blocks instead of clearing the DMA, so
// the end of the note is never cut off.
void soundPump() {
    if (!sndOk || sndIdle) return;
    static int16_t buf[128 * 2];
    static size_t  sent = sizeof(buf);                          // bytes of buf already written
    for (int k = 0; k < 4; k++) {
        if (sent >= sizeof(buf)) {
            if (sndPos >= sndLen) {
                if (!sndTail) { sndIdle = true; return; }
                sndTail--;
            }
            for (int i = 0; i < 128; i++) {
                int16_t v = sndPos < sndLen ? soundSample() : 0;
                buf[i * 2] = v; buf[i * 2 + 1] = v;
            }
            sent = 0;
        }
        size_t wrote = 0;
        i2s_write(SPK_I2S_PORT, (const uint8_t*)buf + sent, sizeof(buf) - sent, &wrote, 0);
        sent += wrote;
        if (sent < sizeof(buf)) return;                         // DMA full: carry on next loop
    }
}
// ------------------------------------------------------------------ host callbacks
uint32_t hMillis() { return millis(); }

void hBeacon() { sendUpdate = true; }

bool hSend(const char* to, const char* text) {
    MSG_Utils::addToOutputBuffer(1, String(to), String(text));     // with ack request, as upstream's keyboard compose does
    return true;
}

void hKb(uint8_t level) {
    if (!keyboardAddress) return;
    Wire.beginTransmission(keyboardAddress);                    // LilyGO keyboard firmware: 0x01 = backlight level
    Wire.write(0x01);
    Wire.write(level);
    Wire.endTransmission();
}

void hScreen(uint8_t level) { analogWrite(TFT_BL, level); }

void hSetting(const TdSettings* s, uint8_t id) {
    bool cfg = false;
    switch (id) {
        case TDS_BRIGHTNESS:    screenBrightness = s->brightness; hScreen(s->brightness); break;
        case TDS_TURN180:       Config.display.turn180 = s->turn180; cfg = true; break;
        case TDS_SOUND_MSG:     Config.notification.messageRxBeep = s->soundMsg; cfg = true; break;
        case TDS_SOUND_TX:      Config.notification.txBeep = s->soundTx; cfg = true; break;
        case TDS_SOUND_STATION: Config.notification.stationBeep = s->soundStation; cfg = true; break;
        case TDS_SOUND_LOWBATT: Config.notification.lowBatteryBeep = s->soundLowBatt; cfg = true; break;
        case TDS_BLUETOOTH:     Config.bluetooth.active = s->bluetooth; cfg = true; break;
        case TDS_DIGI:          digipeaterActive = s->digipeater; break;
        case TDS_PROFILE:
            if (s->profile < Config.beacons.size()) {
                myBeaconsIndex = s->profile;
                currentBeacon = &Config.beacons[myBeaconsIndex];
                STATION_Utils::saveIndex(0, myBeaconsIndex);
                statusUpdate = true;
                sendUpdate = true;
            }
            break;
        default: break;
    }
    if (cfg) Config.writeFile();
    saveUiSoon();
}

void hRadio(uint32_t hz, uint8_t sf, uint8_t cr, uint32_t bw) {
    LoraType& t = Config.loraTypes[loraIndex];
    t.frequency = (long)hz; t.spreadingFactor = sf; t.codingRate4 = cr; t.signalBandwidth = (long)bw;
    Config.writeFile();
    Serial.println("TDUI: radio settings saved, restarting");
    delay(300);
    ESP.restart();
}

void hShortcuts(const TdShortcut*, uint8_t) { saveUiSoon(); }

void hProfile(uint8_t i, const TdProfile* p) {
    if (i >= Config.beacons.size()) return;
    Beacon& b = Config.beacons[i];
    b.callsign = p->callsign; b.profileLabel = p->label;
    b.symbol = String(p->symbol); b.overlay = String(p->overlay);
    b.micE = p->micE; b.comment = p->comment; b.status = p->status;
    b.smartBeaconActive = p->smartBeacon; b.smartBeaconSetting = p->smartSetting; b.gpsEcoMode = p->gpsEco;
    Config.writeFile();
    statusUpdate = true;
}

void hTheme(const TdTheme*) { saveUiSoon(); }

void hWebSetup() {
    Config.wifiAP.active = true;                                // upstream's own "start WiFi AP" path
    Config.writeFile();
    delay(300);
    ESP.restart();
}

void hAprs(const TdAprs* a, const char* email) {
    Config.path = a->path;
    Config.sendCommentAfterXBeacons = a->commentEvery;
    Config.nonSmartBeaconRate = a->fixedRateMin;
    Config.standingUpdateTime = a->standingMin;
    Config.sendAltitude = a->sendAltitude;
    Config.rememberStationTime = a->rememberMin;
    Config.battery.sendVoltage = a->battSend;
    Config.battery.voltageAsTelemetry = a->battTelemetry;
    Config.battery.sendVoltageAlways = a->battAlways;
    Config.battery.monitorVoltage = a->battMonitor;
    Config.battery.sleepVoltage = a->battSleepMv / 1000.0f;
    Config.telemetry.active = a->telActive;
    Config.telemetry.sendTelemetry = a->telSend;
    Config.telemetry.temperatureCorrection = a->tempCorrTenths / 10.0f;
    Config.winlink.password = a->winlinkPass;
    Config.bluetooth.useKISS = a->btKiss;
    Config.bluetooth.sendNMEA = a->btNmea;
    Config.bluetooth.deviceName = a->btName;
    if (email) Config.email = email;
    Config.writeFile();
}

void hLog(const char* t) { Serial.print("TDUI: "); Serial.println(t); }

const TdHost HOST = {
    hMillis, hBeacon, hSend, hSetting, hTone, hKb, hScreen, hRadio, hShortcuts, hProfile, hTheme, hWebSetup, hAprs, hLog
};

// ------------------------------------------------------------------ Config -> model
void loadFromConfig() {
    M.nProfiles = 0;
    for (size_t i = 0; i < Config.beacons.size() && i < TD_MAX_PROFILES; i++) {
        const Beacon& b = Config.beacons[i];
        TdProfile& p = M.profiles[M.nProfiles++];
        copyStr(p.callsign, b.callsign, sizeof(p.callsign));
        copyStr(p.label, b.profileLabel, sizeof(p.label));
        p.symbol = b.symbol.length() ? b.symbol[0] : '[';
        p.overlay = b.overlay.length() ? b.overlay[0] : '/';
        copyStr(p.micE, b.micE, sizeof(p.micE));
        copyStr(p.comment, b.comment, sizeof(p.comment));
        copyStr(p.status, b.status, sizeof(p.status));
        p.smartBeacon = b.smartBeaconActive; p.smartSetting = b.smartBeaconSetting; p.gpsEco = b.gpsEcoMode;
    }
    TdSettings& s = M.settings;                                 // [cfg] settings follow Config
    s.turn180 = Config.display.turn180;
    s.soundMsg = Config.notification.messageRxBeep;
    s.soundTx = Config.notification.txBeep;
    s.soundStation = Config.notification.stationBeep;
    s.soundLowBatt = Config.notification.lowBatteryBeep;
    s.bluetooth = Config.bluetooth.active;
    s.profile = myBeaconsIndex;
    s.digipeater = digipeaterActive;

    TdAprs& a = M.aprs;
    copyStr(a.path, Config.path, sizeof(a.path));
    a.commentEvery = Config.sendCommentAfterXBeacons; a.fixedRateMin = Config.nonSmartBeaconRate;
    a.standingMin = Config.standingUpdateTime; a.sendAltitude = Config.sendAltitude; a.rememberMin = Config.rememberStationTime;
    a.battSend = Config.battery.sendVoltage; a.battTelemetry = Config.battery.voltageAsTelemetry;
    a.battAlways = Config.battery.sendVoltageAlways; a.battMonitor = Config.battery.monitorVoltage;
    a.battSleepMv = (uint16_t)(Config.battery.sleepVoltage * 1000.0f + 0.5f);
    a.telActive = Config.telemetry.active; a.telSend = Config.telemetry.sendTelemetry;
    a.tempCorrTenths = (int16_t)(Config.telemetry.temperatureCorrection * 10.0f + (Config.telemetry.temperatureCorrection < 0 ? -0.5f : 0.5f));
    copyStr(a.winlinkPass, Config.winlink.password, sizeof(a.winlinkPass));
    a.btKiss = Config.bluetooth.useKISS; a.btNmea = Config.bluetooth.sendNMEA;
    copyStr(a.btName, Config.bluetooth.deviceName, sizeof(a.btName));
    copyStr(M.email, Config.email, sizeof(M.email));
    copyStr(M.version, versionNumber + " UI", sizeof(M.version));
}

// Live values, every few hundred ms.
bool        lastFix     = false;
bool        lastBt      = false;
bool        lowBattSent = false;
bool        beaconWas   = false;
uint32_t    battAt      = 0;

void syncLive() {
    uint32_t n = millis();
    if (myBeaconsIndex < Config.beacons.size()) copyStr(M.callsign, Config.beacons[myBeaconsIndex].callsign, sizeof(M.callsign));
    M.settings.profile = myBeaconsIndex;
    M.settings.digipeater = digipeaterActive;
    const LoraType& t = Config.loraTypes[loraIndex];
    M.radioFreqHz = (uint32_t)t.frequency; M.radioSf = (uint8_t)t.spreadingFactor; M.radioCr = (uint8_t)t.codingRate4;
    M.radioBwHz = (uint32_t)t.signalBandwidth; M.radioPower = (int8_t)t.power;

    bool fix = gps.location.isValid() && gps.location.age() < 10000;
    M.gpsFix = fix;
    M.sats = (uint8_t)gps.satellites.value();
    if (fix) {
        M.lat = gps.location.lat(); M.lon = gps.location.lng();
        M.altM = (float)gps.altitude.meters(); M.speedKmh = (float)gps.speed.kmph(); M.courseDeg = (float)gps.course.deg();
    }
    M.timeValid = gps.time.isValid() && gps.date.isValid() && gps.date.year() > 2020;
    if (M.timeValid) {
        M.hh = gps.time.hour(); M.mm = gps.time.minute(); M.ss = gps.time.second();
        M.year = gps.date.year(); M.month = gps.date.month(); M.day = gps.date.day();
    }
    M.smartBeacon = smartBeaconActive && currentBeacon->smartBeaconActive;
    M.beaconIntervalS = (int32_t)(txInterval / 1000);
    uint32_t since = n - lastTxTime;
    M.nextBeaconS = lastTxTime && since < txInterval ? (int32_t)((txInterval - since) / 1000) : -1;

    if (!battAt || n - battAt > 15000) {                        // ADC read: not every loop
        battAt = n;
        float v = BATTERY_Utils::readBatteryVoltage();
        M.hasBattery = v > 2.5f;
        M.battV = v;
        int pct = (int)((v - 3.30f) * 100.0f / (4.15f - 3.30f));
        M.battPct = (uint8_t)(pct < 0 ? 0 : pct > 100 ? 100 : pct);
        M.charging = v > 4.25f;
        if (M.hasBattery && v < 3.45f && !lowBattSent) { lowBattSent = true; TDUI::onLowBattery(); }
        if (v > 3.60f) lowBattSent = false;
    }
    if (fix != lastFix) { lastFix = fix; TDUI::onGpsFix(fix); }
    M.btConnected = bluetoothConnected;
    if (bluetoothConnected != lastBt) { lastBt = bluetoothConnected; TDUI::onBluetooth(bluetoothConnected); }
    if (beaconWas && !sendUpdate) TDUI::onBeaconSent();         // upstream clears sendUpdate once the beacon is out
    beaconWas = sendUpdate;
}

// ------------------------------------------------------------------ input
volatile uint8_t    ballQ[16];
volatile uint8_t    ballHead = 0, ballTail = 0;
volatile uint32_t   ballAt = 0;

void IRAM_ATTR ballPush(uint8_t d) {
    uint32_t n = millis();
    if (n - ballAt < 35) return;                                 // the trackball bounces: one step per 35 ms
    ballAt = n;
    uint8_t next = (ballHead + 1) & 15;
    if (next != ballTail) { ballQ[ballHead] = d; ballHead = next; }
}
void IRAM_ATTR ballUp()    { ballPush(TDB_UP); }
void IRAM_ATTR ballDown()  { ballPush(TDB_DOWN); }
void IRAM_ATTR ballLeft()  { ballPush(TDB_LEFT); }
void IRAM_ATTR ballRight() { ballPush(TDB_RIGHT); }

void inputSetup() {
    // Same pins upstream's JOYSTICK_Utils::setup() configured; our handlers replace its menu handlers.
    pinMode(JOYSTICK_CENTER, INPUT_PULLUP);
    pinMode(JOYSTICK_UP, INPUT_PULLUP);
    pinMode(JOYSTICK_DOWN, INPUT_PULLUP);
    pinMode(JOYSTICK_LEFT, INPUT_PULLUP);
    pinMode(JOYSTICK_RIGHT, INPUT_PULLUP);
    detachInterrupt(digitalPinToInterrupt(JOYSTICK_UP));
    detachInterrupt(digitalPinToInterrupt(JOYSTICK_DOWN));
    detachInterrupt(digitalPinToInterrupt(JOYSTICK_LEFT));
    detachInterrupt(digitalPinToInterrupt(JOYSTICK_RIGHT));
    attachInterrupt(digitalPinToInterrupt(JOYSTICK_UP), ballUp, FALLING);
    attachInterrupt(digitalPinToInterrupt(JOYSTICK_DOWN), ballDown, FALLING);
    attachInterrupt(digitalPinToInterrupt(JOYSTICK_LEFT), ballLeft, FALLING);
    attachInterrupt(digitalPinToInterrupt(JOYSTICK_RIGHT), ballRight, FALLING);
}

bool        btnDown     = false;
uint32_t    btnChange   = 0;
bool        touchDown   = false;
int         touchX      = 0, touchY = 0;
uint32_t    touchPoll   = 0;
uint32_t    touchSeen   = 0;        // last poll that reported a finger
const int   TOUCH_RAW_X0 = 5, TOUCH_RAW_X1 = 314;   // raw GT911 y -> screen x (upstream's values)
const int   TOUCH_RAW_Y0 = 6, TOUCH_RAW_Y1 = 233;   // raw GT911 x -> screen y (flipped)

void readInputs() {
    while (ballTail != ballHead) { uint8_t d = ballQ[ballTail]; ballTail = (ballTail + 1) & 15; TDUI::trackball(d); }

    bool b = digitalRead(BUTTON_PIN) == LOW;
    if (b != btnDown && millis() - btnChange > 25) { btnDown = b; btnChange = millis(); TDUI::trackballButton(b); }

    if (keyboardAddress) {
        Wire.requestFrom(keyboardAddress, (uint8_t)1);
        while (Wire.available()) {
            uint8_t c = (uint8_t)Wire.read();
            if (c == 13 || c == 8 || (c >= 32 && c < 127)) TDUI::key(c);
        }
    }

    if (touchModuleAddress && millis() - touchPoll >= 20) {
        touchPoll = millis();
        if (touch.read()) {
            // Upstream's touch_utils.cpp scaling, but with y flipped: upstream's own touch areas for its
            // bottom buttons (drawn at y 210..238) sit at y 0..28, i.e. its mapping is upside down.
            TP_Point p = touch.getPoint(0);
            int x = map(p.y, TOUCH_RAW_X0, TOUCH_RAW_X1, 0, 320), y = 239 - map(p.x, TOUCH_RAW_Y0, TOUCH_RAW_Y1, 0, 240);
            x = x < 0 ? 0 : x > 319 ? 319 : x;
            y = y < 0 ? 0 : y > 239 ? 239 : y;
            if (Config.display.turn180) { x = 319 - x; y = 239 - y; }
            touchSeen = millis();
            if (!touchDown) { touchDown = true; touchX = x; touchY = y; TDUI::touch(TDT_DOWN, x, y); }
            else if (abs(x - touchX) >= 3 || abs(y - touchY) >= 3) {        // ignore the GT911's 1-2 px jitter
                touchX = x; touchY = y;
                TDUI::touch(TDT_MOVE, x, y);
            }
        } else if (touchDown && millis() - touchSeen >= 60) {
            // The GT911 reports "no new data" between its own scans while the finger is still down:
            // only a 60 ms gap counts as a release, so holds are not cut into a string of taps.
            touchDown = false;
            TDUI::touch(TDT_UP, touchX, touchY);
        }
    }
}

// Sends only the rows that changed since the last frame: one hash per row, changed rows grouped into
// bands. The screen shares its SPI bus with the LoRa radio, so less traffic also frees the radio sooner.
uint32_t    rowHash[240];
bool        rowHashValid = false;
bool        radioUsedBus = false;      // the radio has used the shared SPI bus since the last frame push

void pushFrame() {
    if (radioUsedBus) {
        // The SX1262 shares this SPI bus. After it has used the bus, re-take the bus for the display with
        // a harmless NOP command and send the whole frame, so a small change is never lost.
        radioUsedBus = false;
        rowHashValid = false;
        tft.writecommand(0x00);
    }
    const uint16_t* fb = (const uint16_t*)sprite.getPointer();
    int start = -1, gap = 0;
    for (int y = 0; y <= 240; y++) {
        bool changed = false;
        if (y < 240) {
            const uint32_t* p = (const uint32_t*)(fb + y * 320);
            uint32_t h = 2166136261u;
            for (int i = 0; i < 160; i++) h = (h ^ p[i]) * 16777619u;
            changed = !rowHashValid || h != rowHash[y];
            rowHash[y] = h;
        }
        if (changed) {
            if (start < 0) start = y;
            gap = 0;
        } else if (start >= 0 && (++gap > 6 || y == 240)) {     // merge bands closer than 6 rows
            int end = y - gap + 1;
            sprite.pushSprite(0, start, 0, start, 320, end - start);
            start = -1; gap = 0;
        }
    }
    rowHashValid = true;
}

void renderNow() {
    TDUI::render(gfx);
    pushFrame();
}

// ------------------------------------------------------------------ received packets
String      lastRxKey;
uint32_t    lastRxAt = 0;

}   // namespace

namespace TDUI_Bridge {

bool active() { return uiActive; }

bool lockPins() {
    bool changed = false;
    auto off = [&](bool& flag) { if (flag) { flag = false; changed = true; } };
    off(Config.notification.ledTx);             // pin 13 by default = SX1262 BUSY
    off(Config.notification.ledMessage);        // pin 2 by default = trackball right
    off(Config.notification.ledFlashlight);     // no torch LED on the T-Deck Plus
    off(Config.notification.buzzerActive);      // 33 / 25: PSRAM / not a GPIO on the ESP32-S3 (the UI uses the I2S speaker)
    off(Config.ptt.active);                     // pin 4 by default = battery sense (BATTERY_PIN)
    off(Config.simplifiedTrackerMode);          // would switch the keyboard and messaging off under the UI
    if (changed) Serial.println("TDUI: pin-driving options in tracker_conf.json switched off (T-Deck Plus UI build)");
    return changed;
}

// Wraps upstream's script.js (served as /script-upstream.js): it loads first, then the pin sections
// of the Hardware page are hidden and their inputs disabled, so the browser never even sends them.
const char* webLockScript() {
    return
        "document.write('<script src=\"/script-upstream.js\"><\\/script>');\n"
        "(function(){\n"
        "  function lockRow(id, note){\n"
        "    var el = document.getElementById(id); if (!el) return;\n"
        "    var row = el.closest('.row.my-5'); if (!row || row.dataset.tduiLocked) return;\n"
        "    row.dataset.tduiLocked = '1';\n"
        "    row.querySelectorAll('input,select,textarea').forEach(function(i){ i.checked = false; i.disabled = true; });\n"
        "    for (var c = 1; c < row.children.length; c++) row.children[c].style.display = 'none';\n"
        "    var n = document.createElement('div'); n.className = 'col-lg-9 col-sm-12 text-body-secondary';\n"
        "    n.textContent = note; row.appendChild(n);\n"
        "  }\n"
        "  function lockOne(id){\n"
        "    var el = document.getElementById(id); if (!el) return;\n"
        "    el.checked = false; el.disabled = true;\n"
        "    var box = el.closest('.form-check') || el.parentNode; if (box) box.style.display = 'none';\n"
        "  }\n"
        "  function lock(){\n"
        "    lockRow('notification.ledTx', 'Locked on the T-Deck Plus UI build: LED, buzzer and flashlight pins would land on the radio, trackball or memory pins. Sounds play on the built-in speaker; set them on the device under Settings > Sound.');\n"
        "    lockRow('ptt.active', 'Locked on the T-Deck Plus UI build: the default PTT pin (4) is the battery sense pin. No external radio is keyed from this board.');\n"
        "    lockOne('simplifiedTrackerMode');\n"
        "  }\n"
        "  lock();\n"
        "  document.addEventListener('DOMContentLoaded', lock);\n"
        "  window.addEventListener('load', lock);\n"
        "})();\n";
}

void begin() {
    if (lockPins()) Config.writeFile();         // before upstream's externalPinSetup() runs
    memset(&M, 0, sizeof(M));
    TdSettings& s = M.settings;                                 // first-run defaults (then the saved UI file)
    s.brightness = screenBrightness > 10 ? screenBrightness : 180;
    s.screenTimeout = 2; s.imperial = true; s.kbLight = 2; s.kbLevel = 127; s.kbFlashOnMsg = true;
    s.msgPopup = true; s.lockMsg = true;
    s.volume = 6; s.theme = TD_DEFAULT_THEME; s.timeZone = 0;
    M.nextBeaconS = -1;
    if (!loadUiFile()) TDUI::loadDefaultShortcuts(&M);
    for (int k = 0; k < M.nShortcuts; k++) {       // early builds sent "wrl <lat,lon>", which CA2RXU-15 answers with an empty message
        TdShortcut& sc = M.shortcuts[k];
        if (strcmp(sc.to, "CA2RXU-15") == 0 && strcmp(sc.text, "wrl {POS}") == 0) { strcpy(sc.text, "wrl"); saveUiSoon(); }
    }
    gfx.begin((uint16_t*)sprite.getPointer(), true);
    uiActive = sprite.getPointer() != nullptr;
    if (!uiActive) { Serial.println("TDUI: no sprite buffer, keeping upstream screens"); return; }
    soundSetup();
    TDUI::begin(&M, &HOST);
    TDUI::bootStatus("Starting...", bootPct);
    renderNow();
    analogWrite(TFT_BL, M.settings.brightness);
}

void setupDone() {
    if (!uiActive) return;
    loadFromConfig();
    inputSetup();
    TDUI::markDirty();
    TDUI::bootStatus("Ready", 100);
    renderNow();
    TDUI::bootDone();
    booted = true;
}

String squeeze(String s) {                       // upstream pads its OLED lines with spaces and "** **"
    s.replace("**", ""); s.trim();
    while (s.indexOf("  ") >= 0) s.replace("  ", " ");
    return s;
}

void upstreamText(const String& header, const String& line1, const String& line2) {
    String a = squeeze(header), b = squeeze(line1), c = squeeze(line2);
    String t = a;
    if (b.length()) t += (t.length() ? " - " : "") + b;
    if (c.length()) t += "\n" + c;                                // second line on the boot screen
    if (booted || !uiActive) return;                             // after boot the UI has its own screens (upstream redraws its status every loop)
    Serial.println("upstream: " + t);
    if (bootPct < 90) bootPct += 8;
    TDUI::bootStatus(t.c_str(), bootPct);
    renderNow();
}

void loop() {
    if (!uiActive) return;
    static uint32_t syncAt = 0;
    if (millis() - syncAt >= 250) { syncAt = millis(); syncLive(); }
    readInputs();
    // Upstream lowers the CPU to 80 MHz at the end of setup() to save power. The UI needs full speed
    // only while the screen is on: 240 MHz then, upstream's 80 MHz again once it is off.
    // (APB stays at 80 MHz either way, so I2C, SPI, UART and the radio are unaffected.)
    {
        static uint32_t cpuMhz = 0;
        uint32_t want = TDUI::screenOn() ? 240 : 80;
        if (want != cpuMhz && setCpuFrequencyMhz(want)) cpuMhz = want;
    }
    soundPump();
    if (TDUI::tick()) renderNow();
    if (uiSavePending && (int32_t)(millis() - uiSaveAt) >= 0) { uiSavePending = false; saveUiFile(); }
}
// Called right before and right after the (blocking) radio transmit. The loop does not run while the
// packet is on air, so the screen is redrawn here: the TX light shows for exactly the time on air.
void onTx(bool on, const String& packet) {
    if (!uiActive) return;
    radioUsedBus = true;
    TDUI::onTransmit(on);
    if (!on) {
        // A message packet: SRC>DEST,PATH::ADDRESSEE:text{id  (addressee padded to 9 characters)
        int m = packet.indexOf("::");
        if (m > 0 && (int)packet.length() > m + 12 && packet[m + 11] == ':') {
            String to = packet.substring(m + 2, m + 11); to.trim();
            String text = packet.substring(m + 12), id;
            int brace = text.lastIndexOf('{');
            if (brace >= 0) { id = text.substring(brace + 1); text = text.substring(0, brace); }
            int rb = id.indexOf('}');                   // reply-ack form "{id}ack": keep only our number
            if (rb >= 0) id = id.substring(0, rb);
            if (!text.startsWith("ack") && !text.startsWith("rej")) TDUI::onMessageTransmitted(to.c_str(), text.c_str(), id.c_str());
        }
    }
    if (TDUI::screenOn() && TDUI::tick()) renderNow();
}

void onPacket(const ReceivedLoRaPacket& packet) {
    if (packet.text.length()) radioUsedBus = true;
    if (!uiActive || packet.text.length() < 4 || packet.text.substring(0, 3) != "\x3c\xff\x01") return;
    const APRSPacket& p = lastReceivedPacket;                   // decoded by MSG_Utils::checkReceivedMessage()
    if (p.sender == currentBeacon->callsign || p.sender.length() == 0) return;
    String key = p.sender + ":" + packet.text.substring(packet.text.indexOf(':') + 1);
    if (key == lastRxKey && millis() - lastRxAt < 15000) return;   // digipeated copy
    lastRxKey = key; lastRxAt = millis();

    String to = p.addressee; to.trim();
    if (p.type == 1) {                                          // message
        if (to != currentBeacon->callsign) return;
        // the raw text keeps the message number that upstream strips from p.payload: "text{12" or "text{12}34"
        String raw = packet.text.substring(packet.text.indexOf("::") + 2);
        raw = raw.substring(raw.indexOf(':') + 1);
        raw.trim();
        if (raw.startsWith("ack") || raw.startsWith("rej")) {
            String id = raw.substring(3);
            int e = id.indexOf('}'); if (e >= 0) id = id.substring(0, e);
            id.trim();
            TDUI::onAck(p.sender.c_str(), id.c_str(), raw.startsWith("ack"));
            return;
        }
        String id, replyAck;
        int brace = raw.lastIndexOf('{');
        if (brace >= 0) {
            id = raw.substring(brace + 1);
            int rb = id.indexOf('}');
            if (rb >= 0) { replyAck = id.substring(rb + 1); id = id.substring(0, rb); }
        }
        replyAck.trim();
        if (replyAck.length()) TDUI::onAck(p.sender.c_str(), replyAck.c_str(), true);   // APRS 1.1 reply-ack
        // The sender repeats a message (same number) until it hears our ack, for minutes: show it once.
        if (id.length()) {
            static String seen[16];
            static uint32_t seenAt[16];
            static uint8_t seenNext = 0;
            String k = p.sender + "{" + id + ":" + p.payload.substring(0, 20);
            for (int i = 0; i < 16; i++) if (seen[i] == k && millis() - seenAt[i] < 30UL * 60UL * 1000UL) return;
            seen[seenNext] = k; seenAt[seenNext] = millis(); seenNext = (seenNext + 1) % 16;
        }
        TDUI::onMessage(p.sender.c_str(), p.payload.c_str());
        return;
    }
    int32_t distM = -1;
    int16_t bearing = -1;
    if ((p.type == 0 || p.type == 4) && gps.location.isValid() && (p.latitude != 0 || p.longitude != 0)) {
        distM = (int32_t)TinyGPSPlus::distanceBetween(gps.location.lat(), gps.location.lng(), p.latitude, p.longitude);
        bearing = (int16_t)TinyGPSPlus::courseTo(gps.location.lat(), gps.location.lng(), p.latitude, p.longitude);
    }
    char table = p.overlay.length() ? p.overlay[0] : 0;
    char code = p.symbol.length() ? p.symbol[0] : 0;
    String comment = p.payload; comment.trim();
    TDUI::onStationHeard(p.sender.c_str(), distM, bearing, (int16_t)packet.rssi, (int8_t)packet.snr, comment.c_str(), table, code);
}

}   // namespace TDUI_Bridge

#endif
