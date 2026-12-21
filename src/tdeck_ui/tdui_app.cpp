/* T-Deck Plus UI - screens, navigation, alerts. See tdui_app.h.
 * Written for C++11, no heap, no STL, no Arduino: it runs unchanged in the browser simulator.
 * GPL-3.0-or-later.
 */
#if (defined(TTGO_T_DECK_PLUS) && defined(TDECK_UI)) || defined(TDUI_SIM)

#include "tdui_app.h"
#include "tdui_fonts.h"
#include "tdui_symbols.h"

namespace {

// ------------------------------------------------------------------ themes
// A theme is a handful of base colours (TdTheme); everything else is derived, so any
// combination the user picks in the editor stays readable.
struct Preset {
    const char* name;
    uint32_t    bg, bg2, bar, card, accent, text, dim, ok, warn, bad;
    bool        gradient;
    uint8_t     radius;
    bool        outline;
};

const Preset PRESETS[] = {
    { "Midnight",  0x060A13, 0x10203A, 0x0A111E, 0x142034, 0x46CDE6, 0xE8EEF6, 0x8F9BAC, 0x48CC7C, 0xF6A440, 0xF65852, true,  10, true  },
    { "Daylight",  0xF2F4F8, 0xD9E3F0, 0xFFFFFF, 0xFFFFFF, 0x0064D6, 0x0E141C, 0x4A5462, 0x108C40, 0xC46800, 0xCC2424, true,  10, true  },
    { "Amber",     0x0A0702, 0x221605, 0x140E04, 0x1F1608, 0xFFA614, 0xFFC86E, 0xC88C3C, 0xE2BA46, 0xFF8814, 0xFF5428, true,  8,  true  },
    { "Red night", 0x050000, 0x160303, 0x100202, 0x1C0505, 0xFF4236, 0xFF6054, 0xC43A34, 0xDC5446, 0xFF6E46, 0xFF2C28, false, 8,  true  },
    { "Green",     0x020A06, 0x072414, 0x06120B, 0x0B1E13, 0x40EA7C, 0xBAFFCE, 0x70C08A, 0x40EA7C, 0xE8D454, 0xFF6854, true,  6,  true  },
    { "Graphite",  0x111215, 0x22252C, 0x17181C, 0x23262D, 0xFF7A45, 0xEDEDEF, 0x9A9CA3, 0x5CCB86, 0xF2B544, 0xF0605A, true,  12, false },
    { "Ocean",     0x03121D, 0x08384C, 0x061925, 0x0B2636, 0x2EE6C8, 0xE2F7F8, 0x86AEB8, 0x4DDC8E, 0xF4B450, 0xF46A5E, true,  12, true  },
    { "Violet",    0x0C0814, 0x2A1240, 0x120C1C, 0x1D1430, 0xC08CFF, 0xF1EAFF, 0xA597BE, 0x5CD69A, 0xF5B14A, 0xF4627A, true,  14, false },
    { "Sky",       0x1651DB, 0x2A8193, 0x0A111E, 0x142034, 0x46CDE6, 0xE8EEF6, 0xFFFFFF, 0x48CC7C, 0xF6A440, 0xF65852, true,  8,  true  },   // M7USD's
};
const int N_THEMES = (int)(sizeof(PRESETS) / sizeof(PRESETS[0]));
static_assert(TD_DEFAULT_THEME < sizeof(PRESETS) / sizeof(PRESETS[0]), "default theme must be a preset");

uint16_t C_BG, C_BG2, C_BAR, C_CARD, C_EDGE, C_LINE, C_SEL, C_TEXT, C_DIM, C_FAINT, C_ACCENT, C_ACC_DK, C_ON_ACC, C_OK, C_WARN, C_BAD;
const uint16_t C_WHITE = 0xFFFF;
const uint16_t C_BLACK = 0x0000;
uint32_t RGB_BG, RGB_BG2;
bool     T_GRAD = false, T_OUTLINE = true;
int      R_CARD = 8;            // corner radius of cards and buttons

uint16_t c565(uint32_t c) { return tdRGB((uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c); }
uint32_t mix(uint32_t a, uint32_t b, int t) {      // t 0..256: 0 = a, 256 = b
    uint32_t o = 0;
    for (int s = 0; s <= 16; s += 8) {
        int ca = (int)((a >> s) & 255), cb = (int)((b >> s) & 255);
        o |= (uint32_t)((ca + ((cb - ca) * t) / 256) & 255) << s;
    }
    return o;
}
int lum(uint32_t c) { return (int)((((c >> 16) & 255) * 299 + ((c >> 8) & 255) * 587 + (c & 255) * 114) / 1000); }

void loadPreset(TdTheme& t, uint8_t i) {
    if (i >= N_THEMES) i = TD_DEFAULT_THEME;
    const Preset& p = PRESETS[i];
    t.valid = true; t.preset = i;
    t.bg = p.bg; t.bg2 = p.bg2; t.bar = p.bar; t.card = p.card; t.accent = p.accent; t.text = p.text; t.dim = p.dim;
    t.ok = p.ok; t.warn = p.warn; t.bad = p.bad; t.gradient = p.gradient; t.radius = p.radius; t.outline = p.outline;
}

void applyThemeStruct(const TdTheme& t) {
    bool light = lum(t.bg) > 128;
    RGB_BG = t.bg; RGB_BG2 = t.gradient ? t.bg2 : t.bg;
    T_GRAD = t.gradient; T_OUTLINE = t.outline;
    R_CARD = t.radius > 14 ? 14 : t.radius;
    uint32_t mid = mix(t.bg, RGB_BG2, 128);
    C_BG = c565(t.bg); C_BG2 = c565(RGB_BG2);
    C_BAR = c565(t.bar); C_CARD = c565(t.card);
    C_TEXT = c565(t.text); C_DIM = c565(t.dim); C_ACCENT = c565(t.accent);
    C_EDGE = c565(mix(t.card, t.text, light ? 40 : 30));
    C_LINE = c565(mix(mid, t.text, light ? 46 : 38));
    C_SEL = c565(mix(mid, t.accent, light ? 40 : 52));
    C_FAINT = c565(mix(mid, t.dim, 150));
    uint32_t accDk = light ? mix(t.accent, 0x000000, 24) : mix(t.accent, t.bg, 150);
    C_ACC_DK = c565(accDk);
    C_ON_ACC = c565(lum(accDk) > 150 ? mix(accDk, 0x000000, 200) : mix(0xFFFFFF, t.accent, 30));
    C_OK = c565(t.ok); C_WARN = c565(t.warn); C_BAD = c565(t.bad);
}

void applyTheme(TdModel* m) {
    if (!m->theme.valid) loadPreset(m->theme, m->settings.theme);
    applyThemeStruct(m->theme);
}

// Background colour at screen row y (follows the gradient).
uint16_t bgAt(int y) { return T_GRAD ? c565(mix(RGB_BG, RGB_BG2, y * 256 / (TD_H - 1))) : C_BG; }

// ------------------------------------------------------------------ layout
const int STATUS_H  = 22;
const int TABBAR_Y  = 208;
const int CONTENT_Y = 24;
const int LIST_Y    = 50;
const int LIST_B    = 206;

const uint32_t LONG_PRESS_MS  = 600;
const uint32_t UNLOCK_HOLD_MS = 1000;
const uint32_t LOCKING_MS     = 1500;
const uint32_t DOUBLE_TAP_MS  = 450;

enum Screen : uint8_t { SCR_HOME = 0, SCR_MSGS, SCR_NEAR, SCR_ALERTS, SCR_SETUP, SCR_THREAD, SCR_NEWMSG, SCR_PROFILES, SCR_FORM, SCR_FIND };
enum Popup : uint8_t { POP_NONE = 0, POP_MSG, POP_STATION, POP_CONFIRM, POP_MENU, POP_SCACT, POP_COLOR, POP_VARS };
enum Confirm : uint8_t { CONF_RADIO_ENTER = 1, CONF_RADIO_APPLY, CONF_SC_DELETE, CONF_DIGI, CONF_WEB1, CONF_WEB2, CONF_CONV_DELETE };
enum FormKind : uint8_t { FORM_RADIO = 0, FORM_SC, FORM_PROF, FORM_THEME, FORM_BATT, FORM_ACCT, FORM_BT };
enum FType : uint8_t { F_TEXT = 0, F_CALL, F_NUM, F_CHAR, F_BOOL, F_ENUM, F_BUTTON, F_INFO, F_COLOR, F_SLIDER, F_PREVIEW };
enum FAction : uint8_t { FA_NONE = 0, FA_SAVE, FA_DELETE, FA_USE, FA_VARS, FA_RESET };
enum LockView : uint8_t { LV_LOCATOR = 0, LV_NEXT_TX, LV_MOTION, LV_STATION, LV_STATS, LV_COUNT };

struct Field {
    uint8_t             type;
    uint8_t             action;     // F_BUTTON
    uint8_t             style;      // F_BUTTON: 0 plain, 1 primary, 2 danger
    const char*         label;
    char*               buf;        // text / char fields, F_INFO value
    uint8_t             cap;
    bool*               b;          // F_BOOL
    uint8_t*            e;          // F_ENUM
    const char* const*  opts;       // F_ENUM
    uint8_t             nOpts;
    const char*         cycle;      // F_CHAR: characters the trackball cycles through
    const char*         unit;       // hint shown at the right of the box
    uint32_t*           col;        // F_COLOR (0xRRGGBB)
    uint8_t             lo, hi;     // F_SLIDER range (value in *e)
    bool                secret;     // text shown as *** unless focused
};

struct Note { uint16_t hz, ms; };

struct State {
    TdModel*        m;
    const TdHost*   h;
    uint8_t         screen;
    uint8_t         tab;
    int             sel[5];
    int             scroll[5];
    bool            editing;

    char            peer[10];
    char            compose[TD_MSG_LEN + 1];
    int             threadScroll;
    char            toBuf[10];
    int             newSel;

    uint8_t         pop;
    char            popRef[10];
    char            popText[TD_MSG_LEN + 1];
    uint32_t        popUntil;
    uint32_t        txOnAt, txOffAt;                // TX light: when it came on, when to put it out (0 = lit while on air)
    int             popSel;
    uint8_t         confirmId;
    int             menuSel, menuScroll;
    uint8_t         menuReturnScreen;   // screen to come back to after editing from the quick menu

    // form (radio / quick message / profile editors)
    uint8_t         formKind;
    Field           f[24];
    int             nf, fFocus, fScroll;
    char            fTitle[24];
    char            rfFreq[12], rfSf[4], rfCr[3], rfBw[8], rfPow[12];
    uint32_t        rfNewHz, rfNewBw;
    uint8_t         rfNewSf, rfNewCr;
    int             scIdx;              // -1 = new
    TdShortcut      scEdit;
    int             profSel, profIdx;
    TdProfile       profEdit;
    char            fSym[2], fOvl[2];
    TdTheme         thEdit;             // theme being edited (applied live)
    uint32_t*       cpTarget;           // colour picker
    uint32_t        cpOrig;
    int             cpH, cpS, cpV, cpRow, cpHexN;
    char            cpHex[8];
    const char*     cpLabel;
    TdAprs          aEdit;              // beaconing / battery / email & Winlink forms
    char            aEmail[48];
    char            aFixed[6], aStand[6], aCmt[6], aSleep[8], aTcorr[8];
    char            aSb[3][28];
    char            aSbNote[48];
    uint8_t         pathPreset;         // index into PATH_PRESETS
    bool            btOn;
    uint8_t         btProto;            // 0 KISS, 1 TNC2

    char            toast[44];
    uint32_t        toastUntil;

    uint32_t        lastInput;
    uint32_t        lastKbActivity;
    bool            screenOn;
    uint8_t         kbSent;
    bool            kbSentValid;

    bool            touching, dragged, swallowTouch, touchLong, lockTouchWasOn;
    char            ffCall[10];         // Friend Finder: the station being found
    uint8_t         ffZoom;
    float           ffHdg;              // last GPS course while moving
    uint32_t        ffHdgAt;
    int             tx0, ty0, tyLast;
    uint32_t        touchAt, lastTapAt;

    bool            btnDown, btnLong, btnSwallow;
    uint32_t        btnAt;

    bool            booting;
    char            bootText[80];       // one or two lines (split at '\n')
    uint8_t         bootPct;

    bool            locked;
    uint32_t        lockingAt;
    uint32_t        lockWakeUntil;

    Note            notes[12];
    int             nNotes, noteIdx;
    uint8_t         noteVoice;
    uint32_t        noteNext;

    int             kbFlashLeft;
    uint32_t        kbFlashNext;
    bool            kbFlashOn;

    bool            dirty;
    uint32_t        lastHalf;
    bool            begun;
};

State   S;
TdGfx*  G = nullptr;

// ------------------------------------------------------------------ strings
int  sLen(const char* s) { int n = 0; while (s[n]) n++; return n; }
void sCopy(char* d, const char* s, int cap) { int i = 0; for (; s[i] && i < cap - 1; i++) d[i] = s[i]; d[i] = 0; }
char sUp(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; }
bool sEqI(const char* a, const char* b) { while (*a && sUp(*a) == sUp(*b)) { a++; b++; } return sUp(*a) == sUp(*b); }
bool sEq(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
bool sStarts(const char* s, const char* p) { while (*p) if (*s++ != *p++) return false; return true; }

struct SB {
    char* b; int cap; int n;
    SB(char* buf, int c) : b(buf), cap(c), n(0) { b[0] = 0; }
    SB& s(const char* t) { while (*t && n < cap - 1) b[n++] = *t++; b[n] = 0; return *this; }
    SB& c(char ch) { if (n < cap - 1) { b[n++] = ch; b[n] = 0; } return *this; }
    SB& i(long v, int minDigits = 1) {
        char tmp[12]; int k = 0; bool neg = v < 0; unsigned long u = neg ? (unsigned long)(-v) : (unsigned long)v;
        do { tmp[k++] = (char)('0' + (u % 10)); u /= 10; } while (u && k < 11);
        while (k < minDigits && k < 11) tmp[k++] = '0';
        if (neg) c('-');
        while (k) c(tmp[--k]);
        return *this;
    }
    SB& f(double v, int dec) {
        long scale = 1; for (int k = 0; k < dec; k++) scale *= 10;
        bool neg = v < 0; if (neg) v = -v;
        long whole = (long)(v * scale + 0.5);
        if (neg && whole) c('-');
        i(whole / scale);
        if (dec) { c('.'); i(whole % scale, dec); }
        return *this;
    }
};

// ------------------------------------------------------------------ math / formatting
float sinDeg(float d) {
    while (d > 180.0f) d -= 360.0f;
    while (d < -180.0f) d += 360.0f;
    float x = d * 0.01745329f;
    float y = 1.27323954f * x - 0.40528473f * x * (x < 0 ? -x : x);
    return 0.225f * (y * (y < 0 ? -y : y) - y) + y;
}
float cosDeg(float d) { return sinDeg(d + 90.0f); }
int   iround(float v) { return (int)(v < 0 ? v - 0.5f : v + 0.5f); }

uint32_t nowMs() { return (S.h && S.h->millis) ? S.h->millis() : 0; }
uint32_t nowS() { return nowMs() / 1000; }

const char* compass(int deg) {
    static const char* const pts[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    int d = ((deg % 360) + 360) % 360;
    return pts[((d * 2 + 45) / 90) % 8];
}

void fmtAgo(SB& o, uint32_t atS) {
    uint32_t n = nowS();
    uint32_t d = n > atS ? n - atS : 0;
    if (d < 10) o.s("now");
    else if (d < 60) o.i((long)d).c('s');
    else if (d < 3600) o.i((long)(d / 60)).c('m');
    else if (d < 86400) o.i((long)(d / 3600)).c('h');
    else o.i((long)(d / 86400)).c('d');
}

struct LocalTime;
LocalTime localTime();

void fmtAgoSfx(SB& o, uint32_t atS);
bool fmtClockAt(SB& o, uint32_t atS);       // defined after localTime()

void fmtAgoSfx(SB& o, uint32_t atS) {     // "just now" / "5m ago"
    uint32_t n = nowS();
    if (n <= atS || n - atS < 10) { o.s("just now"); return; }
    fmtAgo(o, atS);
    o.s(" ago");
}

void fmtDist(SB& o, int32_t m) {
    if (m < 0) { o.s("--"); return; }
    if (S.m->settings.imperial) {
        double mi = m / 1609.344;
        if (mi < 10) o.f(mi, 1); else o.i((long)(mi + 0.5));
        o.s(" mi");
    } else {
        if (m < 1000) { o.i(m).s(" m"); return; }
        double km = m / 1000.0;
        if (km < 100) o.f(km, 1); else o.i((long)(km + 0.5));
        o.s(" km");
    }
}

void fmtLocator(SB& o, double lat, double lon) {
    double x = lon + 180.0, y = lat + 90.0;
    int a = (int)(x / 20), b = (int)(y / 10);
    x -= a * 20; y -= b * 10;
    int c = (int)(x / 2), d = (int)(y);
    x -= c * 2; y -= d;
    int e = (int)(x * 12), f = (int)(y * 24);
    o.c((char)('A' + a)).c((char)('A' + b)).c((char)('0' + c)).c((char)('0' + d)).c((char)('a' + e)).c((char)('a' + f));
}

// Fixed point with trailing zeros trimmed: fmtTrim(o, 439912500, 6, 3) -> "439.9125", fmtTrim(o, 125000, 3, 0) -> "125"
void fmtTrim(SB& o, uint32_t v, int dec, int minDec) {
    uint32_t scale = 1;
    for (int k = 0; k < dec; k++) scale *= 10;
    o.i((long)(v / scale));
    char fr[12]; SB f(fr, sizeof(fr)); f.i((long)(v % scale), dec);
    int n = dec;
    while (n > minDec && fr[n - 1] == '0') n--;
    fr[n] = 0;
    if (n) o.c('.').s(fr);
}

// "439.9125" (dec = 6) -> 439912500. Digits and one '.' only.
bool parseFixed(const char* s, int dec, uint32_t maxWhole, uint32_t& out) {
    uint32_t whole = 0, frac = 0; int fd = 0; bool dot = false, any = false;
    for (; *s; s++) {
        if (*s == '.') { if (dot) return false; dot = true; continue; }
        if (*s < '0' || *s > '9') return false;
        any = true;
        if (!dot) { whole = whole * 10 + (uint32_t)(*s - '0'); if (whole > maxWhole) return false; }
        else if (fd < dec) { frac = frac * 10 + (uint32_t)(*s - '0'); fd++; }
    }
    if (!any) return false;
    while (fd < dec) { frac *= 10; fd++; }
    uint32_t scale = 1;
    for (int k = 0; k < dec; k++) scale *= 10;
    out = whole * scale + frac;
    return true;
}

const char* radioRegion(uint32_t hz, uint8_t sf, uint8_t cr) {
    if (hz == 439912500u && sf == 12 && cr == 5) return "UK";
    if (hz == 433775000u && sf == 12 && cr == 5) return "EU";
    if (hz == 434855000u && sf == 9 && cr == 7) return "PL";
    return "Custom";
}

void fmtRadio(SB& o, uint32_t hz, uint8_t sf, uint8_t cr) {
    fmtTrim(o, hz, 6, 3);
    o.s(" SF").i(sf).s(" 4/").i(cr);
}

// ------------------------------------------------------------------ calendar / local time
struct LocalTime { int y, mo, d, h, mi, wd; bool valid; };

int dayOfWeek(int y, int m, int d) {    // 0 = Sunday
    static const int t[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    if (m < 3) y -= 1;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}
bool leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }
int daysIn(int y, int m) {
    static const int dm[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return (m == 2 && leap(y)) ? 29 : dm[(m - 1) % 12];
}
int lastSunday(int y, int m) { int dim = daysIn(y, m); return dim - dayOfWeek(y, m, dim); }

// UK: BST from 01:00 UTC on the last Sunday of March to 01:00 UTC on the last Sunday of October.
bool ukSummer(int y, int m, int d, int h) {
    if (m > 3 && m < 10) return true;
    if (m < 3 || m > 10) return false;
    int ls = lastSunday(y, m);
    if (m == 3) return d > ls || (d == ls && h >= 1);
    return d < ls || (d == ls && h < 1);
}

LocalTime localTime() {
    const TdModel& m = *S.m;
    LocalTime t = { m.year, m.month, m.day, m.hh, m.mm, 0, m.timeValid && m.year >= 2020 && m.month >= 1 && m.month <= 12 && m.day >= 1 };
    if (!t.valid) return t;
    if (m.settings.timeZone == 0 && ukSummer(t.y, t.mo, t.d, t.h)) {
        t.h++;
        if (t.h >= 24) {
            t.h -= 24; t.d++;
            if (t.d > daysIn(t.y, t.mo)) { t.d = 1; t.mo++; if (t.mo > 12) { t.mo = 1; t.y++; } }
        }
    }
    t.wd = dayOfWeek(t.y, t.mo, t.d);
    return t;
}

bool fmtClockAt(SB& o, uint32_t atS) {
    LocalTime t = localTime();
    if (!t.valid) return false;
    uint32_t n = nowS();
    int32_t ago = n > atS ? (int32_t)(n - atS) : 0;
    int32_t sod = t.h * 3600 + t.mi * 60 + S.m->ss - ago;
    sod = ((sod % 86400) + 86400) % 86400;
    o.i(sod / 3600, 2).c(':').i((sod / 60) % 60, 2);
    return true;
}

const char* const DAY_SHORT[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
const char* const DAY_LONG[]  = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
const char* const MONTHS[]    = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };

const char* ordinal(int d) {
    if (d >= 11 && d <= 13) return "th";
    switch (d % 10) { case 1: return "st"; case 2: return "nd"; case 3: return "rd"; default: return "th"; }
}

// ------------------------------------------------------------------ sound / keyboard light / screen
void playPattern(const Note* n, int count) {
    if (!S.h || !S.h->tone || S.m->settings.volume == 0) return;
    S.nNotes = 0;
    for (int k = 0; k < count && k < 12; k++) S.notes[S.nNotes++] = n[k];
    S.noteIdx = 0;
    S.noteNext = nowMs();
}

// Alert styles: a voice plus its own little tune for each event. 0 Hz = rest.
enum SoundEvent : uint8_t { SE_MSG = 0, SE_TX, SE_STATION, SE_LOWBATT, SE_LOCK, SE_UNLOCK, SE_COUNT };
struct Tune { const Note* n; uint8_t count; };
#define TUNE(a) { a, (uint8_t)(sizeof(a) / sizeof(a[0])) }
// Chime: bell voice, rings out
const Note CH_MSG[] = { {1319, 120}, {1568, 120}, {2093, 320} };
const Note CH_TX[]  = { {1568, 160} };
const Note CH_ST[]  = { {1047, 110}, {1319, 200} };
const Note CH_LB[]  = { {1319, 160}, {1047, 160}, {880, 360} };
const Note CH_LK[]  = { {1568, 90}, {1047, 180} };
const Note CH_UL[]  = { {1047, 90}, {1568, 180} };
// Soft: plain sine, gentle
const Note SO_MSG[] = { {880, 150}, {0, 30}, {1175, 240} };
const Note SO_TX[]  = { {1319, 110} };
const Note SO_ST[]  = { {784, 100}, {1047, 140} };
const Note SO_LB[]  = { {880, 220}, {0, 90}, {880, 220} };
const Note SO_LK[]  = { {1319, 80}, {880, 130} };
const Note SO_UL[]  = { {880, 80}, {1319, 130} };
// Marimba: soft wooden tap, quick decay
const Note MA_MSG[] = { {1047, 95}, {1319, 95}, {1568, 95}, {2093, 200} };
const Note MA_TX[]  = { {2093, 110} };
const Note MA_ST[]  = { {1568, 90}, {1175, 140} };
const Note MA_LB[]  = { {784, 130}, {784, 130}, {587, 260} };
const Note MA_LK[]  = { {1319, 80}, {1047, 120} };
const Note MA_UL[]  = { {1047, 80}, {1319, 120} };
// Retro: 8-bit pulse arpeggios
const Note RE_MSG[] = { {1047, 55}, {1319, 55}, {1568, 55}, {2093, 55}, {1568, 55}, {2093, 130} };
const Note RE_TX[]  = { {1760, 70} };
const Note RE_ST[]  = { {1319, 55}, {1760, 90} };
const Note RE_LB[]  = { {880, 90}, {0, 40}, {880, 90}, {0, 40}, {880, 90}, {659, 220} };
const Note RE_LK[]  = { {2093, 45}, {1568, 45}, {1047, 90} };
const Note RE_UL[]  = { {1047, 45}, {1568, 45}, {2093, 90} };
// Classic: the original beeps
const Note CL_MSG[] = { {1100, 100}, {0, 40}, {1100, 100}, {0, 40}, {1480, 160} };
const Note CL_TX[]  = { {1320, 90} };
const Note CL_ST[]  = { {1200, 90}, {600, 90} };
const Note CL_LB[]  = { {1550, 100}, {650, 100}, {1550, 100}, {650, 100} };
const Note CL_LK[]  = { {880, 60}, {660, 90} };
const Note CL_UL[]  = { {660, 60}, {990, 90} };
struct SoundStyle { const char* name; uint8_t voice; Tune t[SE_COUNT]; };
const SoundStyle STYLES[] = {
    { "Chime",   TDV_BELL,    { TUNE(CH_MSG), TUNE(CH_TX), TUNE(CH_ST), TUNE(CH_LB), TUNE(CH_LK), TUNE(CH_UL) } },
    { "Soft",    TDV_SINE,    { TUNE(SO_MSG), TUNE(SO_TX), TUNE(SO_ST), TUNE(SO_LB), TUNE(SO_LK), TUNE(SO_UL) } },
    { "Marimba", TDV_MARIMBA, { TUNE(MA_MSG), TUNE(MA_TX), TUNE(MA_ST), TUNE(MA_LB), TUNE(MA_LK), TUNE(MA_UL) } },
    { "Retro",   TDV_PULSE,   { TUNE(RE_MSG), TUNE(RE_TX), TUNE(RE_ST), TUNE(RE_LB), TUNE(RE_LK), TUNE(RE_UL) } },
    { "Classic", TDV_SQUARE,  { TUNE(CL_MSG), TUNE(CL_TX), TUNE(CL_ST), TUNE(CL_LB), TUNE(CL_LK), TUNE(CL_UL) } },
};
const int N_STYLES = (int)(sizeof(STYLES) / sizeof(STYLES[0]));

// Style index for each alert; the four alerts also have an on/off that upstream keeps in tracker_conf.json.
uint8_t* styleOf(uint8_t id) {
    TdSettings& s = S.m->settings;
    switch (id) {
        case TDS_SOUND_MSG: case TDS_SOUNDSTYLE:          return &s.soundStyle;
        case TDS_SOUND_STATION: case TDS_STYLE_STATION:   return &s.styleStation;
        case TDS_SOUND_TX: case TDS_STYLE_TX:             return &s.styleTx;
        case TDS_SOUND_LOWBATT: case TDS_STYLE_LOWBATT:   return &s.styleLowBatt;
        default:                                          return &s.styleUi;
    }
}
bool* alertOn(uint8_t id) {
    TdSettings& s = S.m->settings;
    switch (id) {
        case TDS_SOUND_MSG: return &s.soundMsg;
        case TDS_SOUND_STATION: return &s.soundStation;
        case TDS_SOUND_TX: return &s.soundTx;
        case TDS_SOUND_LOWBATT: return &s.soundLowBatt;
        default: return nullptr;
    }
}
const uint8_t STYLE_ID_OF_EVENT[SE_COUNT] = { TDS_SOUND_MSG, TDS_SOUND_TX, TDS_SOUND_STATION, TDS_SOUND_LOWBATT, TDS_STYLE_UI, TDS_STYLE_UI };

void playSound(uint8_t ev) {
    uint8_t idx = *styleOf(STYLE_ID_OF_EVENT[ev]);
    if (idx >= N_STYLES) return;                                  // lock / unlock sounds off
    const SoundStyle& st = STYLES[idx];
    S.noteVoice = st.voice;
    playPattern(st.t[ev].n, st.t[ev].count);
}

void kbFlash() {
    if (!S.m->settings.kbFlashOnMsg) return;
    S.kbFlashLeft = 6;
    S.kbFlashNext = nowMs();
    S.kbFlashOn = false;
}

void setScreen(bool on) {
    if (on == S.screenOn) return;
    S.screenOn = on;
    if (S.h && S.h->screenBacklight) S.h->screenBacklight(on ? S.m->settings.brightness : 0);
    S.dirty = true;
}

void wake() {
    S.lastInput = nowMs();
    setScreen(true);
}

uint32_t timeoutMs() {
    static const uint32_t t[] = { 0, 30000, 60000, 120000, 300000 };
    uint8_t i = S.m->settings.screenTimeout;
    return i < 5 ? t[i] : 0;
}

void updateKbLight() {
    const TdSettings& st = S.m->settings;
    uint8_t want = 0;
    uint32_t n = nowMs();
    if (S.kbFlashLeft > 0) {
        want = S.kbFlashOn ? 255 : 0;
    } else if (S.screenOn && !S.locked && !S.booting) {
        if (st.kbLight == 1) want = st.kbLevel;                                  // On
        else if (n - S.lastKbActivity < 10000) want = st.kbLevel;               // Auto: lit after use
    }
    if (!S.kbSentValid || want != S.kbSent) {
        S.kbSent = want;
        S.kbSentValid = true;
        if (S.h && S.h->kbBacklight) S.h->kbBacklight(want);
    }
}

void toast(const char* t) {
    sCopy(S.toast, t, sizeof(S.toast));
    S.toastUntil = nowMs() + 2200;
    S.dirty = true;
}

void logLine(const char* t) { if (S.h && S.h->log) S.h->log(t); }

// ------------------------------------------------------------------ model helpers
int unreadMsgs() {
    int n = 0;
    for (int k = 0; k < TD_MAX_MSGS; k++) if (S.m->msgs[k].used && S.m->msgs[k].unread) n++;
    return n;
}

int notifCount() {
    int n = 0;
    for (int k = 0; k < TD_MAX_NOTIF; k++) if (S.m->notifs[k].used) n++;
    return n;
}

void clearAlerts() {
    for (int k = 0; k < TD_MAX_NOTIF; k++) S.m->notifs[k].used = false;
    S.sel[SCR_ALERTS] = 0;
    S.scroll[SCR_ALERTS] = 0;
    S.dirty = true;
}

TdMessage* addMsg(const char* peer, const char* text, bool outgoing) {
    int slot = -1;
    uint32_t oldest = 0xFFFFFFFFu;
    for (int k = 0; k < TD_MAX_MSGS; k++) {
        if (!S.m->msgs[k].used) { slot = k; break; }
        if (S.m->msgs[k].atS < oldest) { oldest = S.m->msgs[k].atS; slot = k; }
    }
    TdMessage& mm = S.m->msgs[slot];
    sCopy(mm.peer, peer, sizeof(mm.peer));
    sCopy(mm.text, text, sizeof(mm.text));
    mm.atS = nowS();
    mm.outgoing = outgoing;
    mm.unread = !outgoing;
    mm.state = outgoing ? TDM_SENDING : TDM_RECEIVED;
    mm.sentS = 0;
    mm.ackS = 0;
    mm.msgId[0] = 0;
    mm.used = true;
    return &mm;
}

void addNotif(uint8_t kind, const char* title, const char* body, const char* ref) {
    int slot = -1;
    uint32_t oldest = 0xFFFFFFFFu;
    for (int k = 0; k < TD_MAX_NOTIF; k++) {
        if (!S.m->notifs[k].used) { slot = k; break; }
        if (S.m->notifs[k].atS < oldest) { oldest = S.m->notifs[k].atS; slot = k; }
    }
    TdNotif& nn = S.m->notifs[slot];
    nn.kind = kind;
    sCopy(nn.title, title, sizeof(nn.title));
    sCopy(nn.body, body, sizeof(nn.body));
    sCopy(nn.ref, ref ? ref : "", sizeof(nn.ref));
    nn.atS = nowS();
    nn.unread = true;
    nn.used = true;
}

int conversations(int* out, int max) {
    int n = 0;
    for (int k = 0; k < TD_MAX_MSGS; k++) {
        const TdMessage& a = S.m->msgs[k];
        if (!a.used) continue;
        int found = -1;
        for (int j = 0; j < n; j++) if (sEqI(S.m->msgs[out[j]].peer, a.peer)) { found = j; break; }
        if (found >= 0) { if (a.atS >= S.m->msgs[out[found]].atS) out[found] = k; }
        else if (n < max) out[n++] = k;
    }
    for (int x = 1; x < n; x++) for (int y = x; y > 0 && S.m->msgs[out[y]].atS > S.m->msgs[out[y - 1]].atS; y--) {
        int t = out[y]; out[y] = out[y - 1]; out[y - 1] = t;
    }
    return n;
}

int deleteConversation(const char* peer) {
    int n = 0;
    for (int k = 0; k < TD_MAX_MSGS; k++) if (S.m->msgs[k].used && sEqI(S.m->msgs[k].peer, peer)) { S.m->msgs[k].used = false; n++; }
    for (int k = 0; k < TD_MAX_NOTIF; k++) if (S.m->notifs[k].used && sEqI(S.m->notifs[k].ref, peer)) S.m->notifs[k].unread = false;
    return n;
}

int convUnread(const char* peer) {
    int n = 0;
    for (int k = 0; k < TD_MAX_MSGS; k++) if (S.m->msgs[k].used && S.m->msgs[k].unread && sEqI(S.m->msgs[k].peer, peer)) n++;
    return n;
}

int stationOrder(int* out) {
    int n = 0;
    for (int k = 0; k < TD_MAX_STATIONS; k++) if (S.m->stations[k].used) out[n++] = k;
    for (int x = 1; x < n; x++) for (int y = x; y > 0 && S.m->stations[out[y]].heardAtS > S.m->stations[out[y - 1]].heardAtS; y--) {
        int t = out[y]; out[y] = out[y - 1]; out[y - 1] = t;
    }
    return n;
}

int notifOrder(int* out) {
    int n = 0;
    for (int k = 0; k < TD_MAX_NOTIF; k++) if (S.m->notifs[k].used) out[n++] = k;
    for (int x = 1; x < n; x++) for (int y = x; y > 0 && S.m->notifs[out[y]].atS > S.m->notifs[out[y - 1]].atS; y--) {
        int t = out[y]; out[y] = out[y - 1]; out[y - 1] = t;
    }
    return n;
}

const TdMessage* latestUnread() {
    const TdMessage* best = nullptr;
    for (int k = 0; k < TD_MAX_MSGS; k++) {
        const TdMessage& mm = S.m->msgs[k];
        if (mm.used && mm.unread && (!best || mm.atS >= best->atS)) best = &mm;
    }
    return best;
}

TdStation* findStation(const char* call) {
    for (int k = 0; k < TD_MAX_STATIONS; k++) if (S.m->stations[k].used && sEqI(S.m->stations[k].call, call)) return &S.m->stations[k];
    return nullptr;
}

const TdStation* lastHeard() {
    int idx[TD_MAX_STATIONS];
    return stationOrder(idx) ? &S.m->stations[idx[0]] : nullptr;
}

// ------------------------------------------------------------------ quick messages
// Defaults = what upstream's own menus send (keyboard_utils.cpp).
struct DefShortcut { const char* label; const char* to; const char* text; };
const DefShortcut DEFAULT_SHORTCUTS[] = {
    { "APRSThursday join",  "ANSRVR",    "CQ HOTG Happy #APRSThursday from LoRa Tracker 73!" },
    { "APRSThursday post",  "APRSPH",    "HOTG Happy #APRSThursday from LoRa Tracker 73!" },
    { "APRSThursday stay",  "ANSRVR",    "K HOTG" },
    { "APRSThursday leave", "ANSRVR",    "U HOTG" },
    { "WX report here",     "CA2RXU-15", "wrl" },          // the service looks up our last position itself
    { "Email my position",  "9M2PJU-4",  "posmsg {EMAIL}" },
    { "Nearest hospital",   "9M2PJU-4",  "hospital" },
    { "Nearest police",     "9M2PJU-4",  "police" },
    { "Nearest fire stn",   "9M2PJU-4",  "fire_station" },
    { "Winlink login",      "WLNK-1",    "Start" },
    { "Winlink list mail",  "WLNK-1",    "L" },
    { "Winlink read mail",  "WLNK-1",    "R" },
    { "Winlink new mail",   "WLNK-1",    "SP" },
    { "Winlink send mail",  "WLNK-1",    "/EX" },
    { "Winlink logout",     "WLNK-1",    "B" },
};

void saveShortcuts() {
    if (S.h && S.h->shortcutsChanged) S.h->shortcutsChanged(S.m->shortcuts, S.m->nShortcuts);
}

void deleteShortcut(int i) {
    TdModel& m = *S.m;
    if (i < 0 || i >= m.nShortcuts) return;
    for (int k = i; k + 1 < m.nShortcuts; k++) m.shortcuts[k] = m.shortcuts[k + 1];
    m.nShortcuts--;
    saveShortcuts();
}

// Message variables: typed (or inserted from the picker) into a quick message, filled in when it is picked.
enum VarId : uint8_t { V_POS = 0, V_LOC, V_LOC4, V_LAT, V_LON, V_ALT, V_SPD, V_CRS, V_HDG, V_SATS, V_BATT, V_BATP,
                       V_TIME, V_DATE, V_UP, V_CALL, V_LAST, V_FREQ, V_EMAIL, V_TEMP, V_HUM, V_PRES, V_COUNT };
struct VarDef { const char* tok; const char* desc; uint8_t needs; };     // needs: 1 GPS fix, 2 weather sensor
const VarDef VARS[V_COUNT] = {
    { "{POS}",   "Lat,lon",     1 }, { "{LOC}",  "Locator",    1 }, { "{LOC4}", "Locator 4",  1 },
    { "{LAT}",   "Latitude",    1 }, { "{LON}",  "Longitude",  1 }, { "{ALT}",  "Altitude",   1 },
    { "{SPD}",   "Speed",       1 }, { "{CRS}",  "Course",     1 }, { "{HDG}",  "Heading",    1 },
    { "{SATS}",  "Satellites",  0 }, { "{BATT}", "Battery V",  0 }, { "{BAT%}", "Battery %",  0 },
    { "{TIME}",  "Time",        0 }, { "{DATE}", "Date",       0 }, { "{UP}",   "Uptime",     0 },
    { "{CALL}",  "My call",     0 }, { "{LAST}", "Last heard", 0 }, { "{FREQ}", "Frequency",  0 },
    { "{EMAIL}", "Email",       0 }, { "{TEMP}", "Temperature", 2 }, { "{HUM}", "Humidity",   2 },
    { "{PRES}",  "Pressure",    2 },
};

bool varShown(int k) { return VARS[k].needs != 2 || S.m->wxValid; }
int  nVarsShown() { int n = 0; for (int k = 0; k < V_COUNT; k++) if (varShown(k)) n++; return n; }
int  varAt(int i) { for (int k = 0; k < V_COUNT; k++) if (varShown(k) && i-- == 0) return k; return -1; }

// Writes the value of a variable; false (and nothing written) when it is not available right now.
bool varValue(int id, SB& o) {
    const TdModel& m = *S.m;
    const TdSettings& st = m.settings;
    if (VARS[id].needs == 1 && !m.gpsFix) return false;
    if (VARS[id].needs == 2 && !m.wxValid) return false;
    switch (id) {
        case V_POS:  o.f(m.lat, 4).c(',').f(m.lon, 4); break;
        case V_LOC:  fmtLocator(o, m.lat, m.lon); break;
        case V_LOC4: { char l[8]; SB t(l, sizeof(l)); fmtLocator(t, m.lat, m.lon); l[4] = 0; o.s(l); break; }
        case V_LAT:  o.f(m.lat, 4); break;
        case V_LON:  o.f(m.lon, 4); break;
        case V_ALT:  if (st.altFeet) o.i((long)(m.altM * 3.28084f + 0.5f)).s("ft"); else o.i((long)(m.altM + 0.5f)).c('m'); break;
        case V_SPD:  if (st.imperial) o.i((long)(m.speedKmh * 0.621371f + 0.5f)).s("mph"); else o.i((long)(m.speedKmh + 0.5f)).s("km/h"); break;
        case V_CRS:  o.i((long)m.courseDeg, 3); break;
        case V_HDG:  o.s(compass((int)m.courseDeg)); break;
        case V_SATS: o.i(m.sats); break;
        case V_BATT: if (!m.hasBattery) return false; o.f(m.battV, 2).c('V'); break;
        case V_BATP: if (!m.hasBattery) return false; o.i(m.battPct).c('%'); break;
        case V_TIME: { LocalTime t = localTime(); if (!t.valid) return false; o.i(t.h, 2).c(':').i(t.mi, 2); break; }
        case V_DATE: {
            LocalTime t = localTime(); if (!t.valid) return false;
            const char* mn = MONTHS[t.mo - 1];
            o.i(t.d).c(' ').c(mn[0]).c(mn[1]).c(mn[2]);
            break;
        }
        case V_UP: {
            uint32_t u = nowS();
            if (u >= 3600) o.i((long)(u / 3600)).c('h').i((long)(u / 60 % 60), 2).c('m'); else o.i((long)(u / 60)).c('m');
            break;
        }
        case V_CALL: o.s(m.callsign); break;
        case V_LAST: { const TdStation* h = lastHeard(); if (!h) return false; o.s(h->call); break; }
        case V_FREQ: fmtTrim(o, m.radioFreqHz, 6, 3); break;
        case V_EMAIL: if (!m.email[0]) return false; o.s(m.email); break;
        case V_TEMP: { float v = st.tempF ? m.tempC * 1.8f + 32.0f : m.tempC; o.f(v, 1).c(st.tempF ? 'F' : 'C'); break; }
        case V_HUM:  o.i((long)(m.humidity + 0.5f)).c('%'); break;
        case V_PRES: o.i((long)(m.pressureHpa + 0.5f)).s("hPa"); break;
        default: return false;
    }
    return true;
}

// Fills the variables in t. Returns 0 when all were filled, 1 when a GPS value was missing, 2 for anything else.
int expandTemplate(const char* t, char* out, int cap) {
    SB o(out, cap);
    int miss = 0;
    while (*t) {
        int id = -1;
        if (*t == '{') for (int k = 0; k < V_COUNT; k++) if (sStarts(t, VARS[k].tok)) { id = k; break; }
        if (id < 0) { o.c(*t++); continue; }
        t += sLen(VARS[id].tok);
        if (!varValue(id, o) && !miss) miss = VARS[id].needs == 1 ? 1 : 2;
    }
    while (o.n > 0 && out[o.n - 1] == ' ') out[--o.n] = 0;
    return miss;
}

// ------------------------------------------------------------------ APRS symbols (primary table '/')
const char SYMBOL_CYCLE[] = "[>bkvj<RUsY'-yOXeafu";
const char* symbolName(char sym, char table) {
    if (table != '/') return "alt table";
    switch (sym) {
        case '[': return "Person";      case '>': return "Car";        case 'b': return "Bicycle";
        case 'k': return "Pickup";      case 'v': return "Van";        case 'j': return "Jeep";
        case '<': return "Motorcycle";  case 'R': return "RV";         case 'U': return "Bus";
        case 's': return "Boat";        case 'Y': return "Yacht";      case '\'': return "Aircraft";
        case '-': return "House";       case 'y': return "House+Yagi"; case 'O': return "Balloon";
        case 'X': return "Helicopter";  case 'e': return "Horse";      case 'a': return "Ambulance";
        case 'f': return "Fire truck";  case 'u': return "Truck";      default: return "";
    }
}
const char* const SMART_NAMES[] = { "Runner", "Bike", "Car" };

// ------------------------------------------------------------------ settings table
enum RowType : uint8_t { R_HDR = 0, R_BOOL, R_ENUM, R_SLIDER, R_INFO, R_ACTION, R_RADIO, R_PROFILES, R_THEME, R_FORM };
struct Row { uint8_t type; uint8_t id; const char* label; };

enum InfoId : uint8_t { INFO_FW = 0, INFO_BATT, INFO_UI };
enum ActionId : uint8_t { ACT_TESTSOUND = 0, ACT_WEBSETUP };
enum FormRowId : uint8_t { RF_EMAIL = 0, RF_WINLINK, RF_BATT, RF_BT };
enum { ID_NEAR = 200 };    // R_ENUM row backed by TdAprs.rememberMin (not a TdSettings value)

const Row ROWS[] = {
    { R_HDR,      0,                  "Display" },
    { R_SLIDER,   TDS_BRIGHTNESS,     "Brightness" },
    { R_ENUM,     TDS_TIMEOUT,        "Screen timeout" },
    { R_THEME,    TDS_THEME,          "Theme" },
    { R_ENUM,     TDS_TIMEZONE,       "Clock" },
    { R_HDR,      0,                  "Units" },
    { R_ENUM,     TDS_UNITS,          "Speed & distance" },
    { R_ENUM,     TDS_ALTUNIT,        "Altitude" },
    { R_ENUM,     TDS_TEMPUNIT,       "Temperature" },
    { R_HDR,      0,                  "Keyboard" },
    { R_ENUM,     TDS_KBLIGHT,        "Backlight" },
    { R_SLIDER,   TDS_KBLEVEL,        "Backlight level" },
    { R_BOOL,     TDS_KBFLASH,        "Flash on new message" },
    { R_HDR,      0,                  "Messages" },
    { R_BOOL,     TDS_MSG_POPUP,      "Pop-up for new messages" },
    { R_BOOL,     TDS_LOCK_MSG,       "Show on lock screen" },
    { R_HDR,      0,                  "Sound" },
    { R_SLIDER,   TDS_VOLUME,         "Volume" },
    { R_ENUM,     TDS_SOUND_MSG,      "Message alert" },
    { R_ENUM,     TDS_SOUND_STATION,  "Station heard" },
    { R_ENUM,     TDS_SOUND_TX,       "Beacon TX" },
    { R_ENUM,     TDS_SOUND_LOWBATT,  "Low battery" },
    { R_ENUM,     TDS_STYLE_UI,       "Lock & unlock" },
    { R_ACTION,   ACT_TESTSOUND,      "Test sound" },
    { R_HDR,      0,                  "Radio & APRS" },
    { R_PROFILES, 0,                  "Beacon profiles" },
    { R_RADIO,    0,                  "Radio & beaconing" },
    { R_BOOL,     TDS_DIGI,           "Digipeater" },
    { R_FORM,     RF_BT,              "Bluetooth" },
    { R_ENUM,     ID_NEAR,            "Near list keeps" },
    { R_HDR,      0,                  "Email & Winlink" },
    { R_FORM,     RF_EMAIL,           "Email" },
    { R_FORM,     RF_WINLINK,         "Winlink password" },
    { R_HDR,      0,                  "System" },
    { R_FORM,     RF_BATT,            "Battery & telemetry" },
    { R_ACTION,   ACT_WEBSETUP,       "Web setup (WiFi)" },
    { R_INFO,     INFO_FW,            "Firmware" },
    { R_INFO,     INFO_BATT,          "Battery" },
    { R_INFO,     INFO_UI,            "UI design" },
};
const int N_ROWS = (int)(sizeof(ROWS) / sizeof(ROWS[0]));
const int ROW_H = 26, HDR_H = 22;

int rPop() { return R_CARD + 4 > 16 ? 16 : R_CARD + 4; }

int rowY(int r) { int y = 0; for (int k = 0; k < r; k++) y += ROWS[k].type == R_HDR ? HDR_H : ROW_H; return y; }
int rowsHeight() { return rowY(N_ROWS); }

bool settingBool(uint8_t id) {
    const TdSettings& s = S.m->settings;
    switch (id) {
        case TDS_TURN180: return s.turn180;
        case TDS_KBFLASH: return s.kbFlashOnMsg;
        case TDS_SOUND_MSG: return s.soundMsg;
        case TDS_SOUND_TX: return s.soundTx;
        case TDS_SOUND_STATION: return s.soundStation;
        case TDS_SOUND_LOWBATT: return s.soundLowBatt;
        case TDS_BLUETOOTH: return s.bluetooth;
        case TDS_DIGI: return s.digipeater;
        case TDS_MSG_POPUP: return s.msgPopup;
        case TDS_LOCK_MSG: return s.lockMsg;
        default: return false;
    }
}

void settingValueText(uint8_t id, SB& o) {
    const TdSettings& s = S.m->settings;
    switch (id) {
        case TDS_TIMEOUT: { static const char* const t[] = { "Never", "30 s", "1 min", "2 min", "5 min" }; o.s(t[s.screenTimeout % 5]); break; }
        case TDS_UNITS: o.s(s.imperial ? "mph, miles" : "km/h, km"); break;
        case TDS_ALTUNIT: o.s(s.altFeet ? "feet" : "metres"); break;
        case TDS_TEMPUNIT: o.c('\x7f').c(s.tempF ? 'F' : 'C'); break;
        case TDS_KBLIGHT: o.s(s.kbLight == 1 ? "On" : "Auto"); break;
        case TDS_THEME: o.s(PRESETS[s.theme % N_THEMES].name); break;
        case TDS_SOUND_MSG: case TDS_SOUND_STATION: case TDS_SOUND_TX: case TDS_SOUND_LOWBATT: case TDS_STYLE_UI: {
            bool* on = alertOn(id);
            uint8_t st = *styleOf(id);
            o.s((on && !*on) || st >= N_STYLES ? "Off" : STYLES[st].name);
            break;
        }
        case TDS_TIMEZONE: o.s(s.timeZone == 0 ? "UK (GMT/BST)" : "UTC"); break;
        case ID_NEAR: o.i(S.m->aprs.rememberMin).s(" min"); break;
        default: break;
    }
}

void sliderInfo(uint8_t id, int& v, int& lo, int& hi, int& step) {
    const TdSettings& s = S.m->settings;
    switch (id) {
        case TDS_BRIGHTNESS: v = s.brightness; lo = 10; hi = 255; step = 15; break;
        case TDS_KBLEVEL:    v = s.kbLevel;    lo = 30; hi = 255; step = 15; break;
        default:             v = s.volume;     lo = 0;  hi = 10;  step = 1;  break;
    }
}

void changed(uint8_t id) {
    TdSettings& s = S.m->settings;
    if (id == TDS_BRIGHTNESS && S.h && S.h->screenBacklight) S.h->screenBacklight(s.brightness);
    if (id == TDS_KBLEVEL || id == TDS_KBLIGHT) S.lastKbActivity = nowMs();
    if (id == TDS_THEME) applyTheme(S.m);
    if (id == TDS_VOLUME) playSound(SE_TX);
    if (id == TDS_STYLE_UI) playSound(SE_UNLOCK);
    if (id == TDS_SOUND_MSG && s.soundMsg) playSound(SE_MSG);
    if (id == TDS_SOUND_TX && s.soundTx) playSound(SE_TX);
    if (id == TDS_SOUND_STATION && s.soundStation) playSound(SE_STATION);
    if (id == TDS_SOUND_LOWBATT && s.soundLowBatt) playSound(SE_LOWBATT);
    if (id == TDS_TURN180) toast("Applies after restart");
    if (S.h && S.h->settingChanged) S.h->settingChanged(&s, id);
    S.dirty = true;
}

void toggleBool(uint8_t id) {
    TdSettings& s = S.m->settings;
    switch (id) {
        case TDS_TURN180: s.turn180 = !s.turn180; break;
        case TDS_KBFLASH: s.kbFlashOnMsg = !s.kbFlashOnMsg; break;
        case TDS_SOUND_MSG: s.soundMsg = !s.soundMsg; break;
        case TDS_SOUND_TX: s.soundTx = !s.soundTx; break;
        case TDS_SOUND_STATION: s.soundStation = !s.soundStation; break;
        case TDS_SOUND_LOWBATT: s.soundLowBatt = !s.soundLowBatt; break;
        case TDS_BLUETOOTH: s.bluetooth = !s.bluetooth; break;
        case TDS_DIGI: s.digipeater = !s.digipeater; break;
        case TDS_MSG_POPUP: s.msgPopup = !s.msgPopup; break;
        case TDS_LOCK_MSG: s.lockMsg = !s.lockMsg; break;
        default: return;
    }
    changed(id);
}

void fitText(char* t, int maxw);
void saveAprs() { if (S.h && S.h->aprsChanged) S.h->aprsChanged(&S.m->aprs, S.m->email); S.dirty = true; }

void cycleEnum(uint8_t id, int dir) {
    TdSettings& s = S.m->settings;
    if (id == ID_NEAR) {        // upstream web page: 15 min or more
        static const uint16_t V[] = { 15, 20, 30, 45, 60, 90, 120 };
        const int n = (int)(sizeof(V) / sizeof(V[0]));
        uint16_t cur = S.m->aprs.rememberMin;
        int k = 0;
        while (k < n && V[k] < cur) k++;            // first preset >= current (custom values snap to the next one)
        if (k < n && V[k] == cur) k += dir;
        else if (dir < 0) k -= 1;
        k = (k % n + n) % n;
        S.m->aprs.rememberMin = V[k];
        saveAprs();
        return;
    }
    switch (id) {
        case TDS_TIMEOUT: s.screenTimeout = (uint8_t)((s.screenTimeout + 5 + dir) % 5); break;
        case TDS_UNITS: s.imperial = !s.imperial; break;
        case TDS_ALTUNIT: s.altFeet = !s.altFeet; break;
        case TDS_TEMPUNIT: s.tempF = !s.tempF; break;
        case TDS_KBLIGHT: s.kbLight = s.kbLight == 1 ? 2 : 1; break;
        case TDS_THEME: s.theme = (uint8_t)((s.theme + N_THEMES + dir) % N_THEMES); loadPreset(S.m->theme, s.theme); break;
        case TDS_TIMEZONE: s.timeZone = s.timeZone ? 0 : 1; break;
        case TDS_SOUND_MSG: case TDS_SOUND_STATION: case TDS_SOUND_TX: case TDS_SOUND_LOWBATT: case TDS_STYLE_UI: {
            // One list per alert: Off, then each style. The on/off half is upstream's setting.
            bool* on = alertOn(id);
            uint8_t* st = styleOf(id);
            int cur = on ? (*on ? (*st % N_STYLES) + 1 : 0) : (*st >= N_STYLES ? 0 : *st + 1);
            int nx = ((cur + dir) % (N_STYLES + 1) + N_STYLES + 1) % (N_STYLES + 1);
            if (nx) *st = (uint8_t)(nx - 1);
            if (on) *on = nx != 0; else if (!nx) *st = N_STYLES;
            uint8_t styleId = id == TDS_SOUND_MSG ? TDS_SOUNDSTYLE : id == TDS_SOUND_STATION ? TDS_STYLE_STATION
                            : id == TDS_SOUND_TX ? TDS_STYLE_TX : id == TDS_SOUND_LOWBATT ? TDS_STYLE_LOWBATT : TDS_STYLE_UI;
            if (on && S.h && S.h->settingChanged) S.h->settingChanged(&s, styleId);   // the style half (UI file)
            break;
        }
        default: return;
    }
    changed(id);
}

void setSlider(uint8_t id, int v) {
    int cur, lo, hi, step;
    sliderInfo(id, cur, lo, hi, step);
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    TdSettings& s = S.m->settings;
    if (id == TDS_BRIGHTNESS) s.brightness = (uint8_t)v;
    else if (id == TDS_KBLEVEL) s.kbLevel = (uint8_t)v;
    else s.volume = (uint8_t)v;
    changed(id);
}

void adjustSlider(uint8_t id, int dir) {
    int v, lo, hi, step;
    sliderInfo(id, v, lo, hi, step);
    setSlider(id, v + dir * step);
}

void useProfile(int i) {
    TdModel& m = *S.m;
    if (i < 0 || i >= m.nProfiles) return;
    m.settings.profile = (uint8_t)i;
    sCopy(m.callsign, m.profiles[i].callsign, sizeof(m.callsign));
    changed(TDS_PROFILE);
    char t[44]; SB o(t, sizeof(t)); o.s("Now beaconing as ").s(m.callsign);
    toast(t);
}

// ------------------------------------------------------------------ popups
void confirm(uint8_t id) {
    S.pop = POP_CONFIRM;
    S.confirmId = id;
    S.popSel = 0;           // Cancel is the default
    S.dirty = true;
}

const int MENU_X = 16, MENU_W = 288, MENU_Y = 20, MENU_H = 200, MENU_RH = 26, MENU_TOP = MENU_Y + 28, MENU_VIEW = MENU_H - 34;

int menuCount() { return S.pop == POP_VARS ? nVarsShown() : S.m->nShortcuts + 1; }   // shortcuts + "Add"

void menuEnsureVisible() {
    int s = S.menuSel;
    if (s * MENU_RH < S.menuScroll) S.menuScroll = s * MENU_RH;
    if (s * MENU_RH + MENU_RH > S.menuScroll + MENU_VIEW) S.menuScroll = s * MENU_RH + MENU_RH - MENU_VIEW;
    if (S.menuScroll < 0) S.menuScroll = 0;
}

void openShortcutMenu(int sel = 0) {
    S.pop = POP_MENU;
    S.menuSel = sel < menuCount() ? sel : 0;
    S.menuScroll = 0;
    menuEnsureVisible();
    S.menuReturnScreen = S.screen;
    S.dirty = true;
}

void showStationPopup(const char* call) {
    sCopy(S.popRef, call, sizeof(S.popRef));
    S.pop = POP_STATION;
    S.popSel = 0;
    S.popUntil = 0;
    S.dirty = true;
}

// ------------------------------------------------------------------ navigation
void gotoTab(int t) {
    if (t < 0) t = 4;
    if (t > 4) t = 0;

    S.tab = (uint8_t)t;
    S.screen = (uint8_t)t;
    S.editing = false;
    S.dirty = true;
}

void openThread(const char* peer) {
    sCopy(S.peer, peer, sizeof(S.peer));
    S.threadScroll = 0;
    for (int k = 0; k < TD_MAX_MSGS; k++) if (S.m->msgs[k].used && sEqI(S.m->msgs[k].peer, peer)) S.m->msgs[k].unread = false;
    for (int k = 0; k < TD_MAX_NOTIF; k++) if (S.m->notifs[k].used && S.m->notifs[k].kind == TDN_MESSAGE && sEqI(S.m->notifs[k].ref, peer)) S.m->notifs[k].unread = false;
    S.screen = SCR_THREAD;
    S.tab = SCR_MSGS;
    S.pop = POP_NONE;
    S.dirty = true;
}

void openNewMsg() {
    S.toBuf[0] = 0;
    S.newSel = -1;
    S.screen = SCR_NEWMSG;
    S.tab = SCR_MSGS;
    S.dirty = true;
}

// ------------------------------------------------------------------ forms
Field& addField(uint8_t type, const char* label) {
    Field& f = S.f[S.nf++];
    f = Field();
    f.type = type;
    f.label = label;
    return f;
}
void addText(uint8_t type, const char* label, char* buf, int cap, const char* unit = nullptr) {
    Field& f = addField(type, label); f.buf = buf; f.cap = (uint8_t)cap; f.unit = unit;
}
void addButton(const char* label, uint8_t action, uint8_t style) {
    Field& f = addField(F_BUTTON, label); f.action = action; f.style = style;
}

void openForm(uint8_t kind, const char* title) {
    S.formKind = kind;
    sCopy(S.fTitle, title, sizeof(S.fTitle));
    S.fFocus = 0;
    S.fScroll = 0;
    S.screen = SCR_FORM;
    S.pop = POP_NONE;
    S.dirty = true;
}

void addBeaconFields();
void formFocus(int i);

void openRadioForm() {
    const TdModel& m = *S.m;
    { SB o(S.rfFreq, sizeof(S.rfFreq)); fmtTrim(o, m.radioFreqHz, 6, 3); }
    { SB o(S.rfSf, sizeof(S.rfSf)); o.i(m.radioSf); }
    { SB o(S.rfCr, sizeof(S.rfCr)); o.i(m.radioCr); }
    { SB o(S.rfBw, sizeof(S.rfBw)); fmtTrim(o, m.radioBwHz, 3, 0); }
    { SB o(S.rfPow, sizeof(S.rfPow)); o.i(m.radioPower).s(" dBm"); }
    S.nf = 0;
    addField(F_INFO, "LoRa: must match your area and licence");
    addText(F_NUM, "Frequency", S.rfFreq, sizeof(S.rfFreq), "MHz");
    addText(F_NUM, "Spreading factor", S.rfSf, sizeof(S.rfSf), "7 - 12");
    addText(F_NUM, "Coding rate  4/", S.rfCr, sizeof(S.rfCr), "5 - 8");
    addText(F_NUM, "Bandwidth", S.rfBw, sizeof(S.rfBw), "kHz");
    { Field& f = addField(F_INFO, "Power"); f.buf = S.rfPow; }
    S.aEdit = S.m->aprs;
    addBeaconFields();
    addButton("Save", FA_SAVE, 2);
    openForm(FORM_RADIO, "Radio & beaconing");
    S.tab = SCR_SETUP;
    formFocus(1);
}

void openShortcutForm(int idx) {
    S.scIdx = idx;
    if (idx >= 0) S.scEdit = S.m->shortcuts[idx];
    else S.scEdit = TdShortcut();
    S.nf = 0;
    addText(F_TEXT, "Name", S.scEdit.label, sizeof(S.scEdit.label));
    addText(F_CALL, "To", S.scEdit.to, sizeof(S.scEdit.to));
    addText(F_TEXT, "Message", S.scEdit.text, sizeof(S.scEdit.text));
    addButton("Insert a variable  { }", FA_VARS, 0);
    addField(F_INFO, "Variables fill in when you pick the message");
    addButton("Save", FA_SAVE, 1);
    if (idx >= 0) addButton("Delete", FA_DELETE, 2);
    openForm(FORM_SC, idx >= 0 ? "Edit quick message" : "New quick message");
}

void openProfileForm(int idx) {
    S.profIdx = idx;
    S.profEdit = S.m->profiles[idx];
    TdProfile& p = S.profEdit;
    if (!p.symbol) p.symbol = '[';
    if (!p.overlay) p.overlay = '/';
    if (p.smartSetting > 2) p.smartSetting = 0;
    S.fSym[0] = p.symbol; S.fSym[1] = 0;
    S.fOvl[0] = p.overlay; S.fOvl[1] = 0;
    S.nf = 0;
    addText(F_CALL, "Callsign", p.callsign, sizeof(p.callsign));
    addText(F_TEXT, "Profile label", p.label, sizeof(p.label));
    { Field& f = addField(F_CHAR, "Symbol"); f.buf = S.fSym; f.cap = 2; f.cycle = SYMBOL_CYCLE; }
    { Field& f = addField(F_CHAR, "Table / overlay"); f.buf = S.fOvl; f.cap = 2; f.cycle = "/\\"; }
    addText(F_TEXT, "Comment", p.comment, sizeof(p.comment));
    addText(F_TEXT, "Status", p.status, sizeof(p.status));
    addText(F_TEXT, "Mic-E", p.micE, sizeof(p.micE));
    { Field& f = addField(F_BOOL, "Smart beacon"); f.b = &p.smartBeacon; }
    { Field& f = addField(F_ENUM, "Smart beacon for"); f.e = &p.smartSetting; f.opts = SMART_NAMES; f.nOpts = 3; }
    { Field& f = addField(F_BOOL, "GPS eco mode"); f.b = &p.gpsEco; }
    if (S.m->settings.profile != idx) addButton("Save + use this profile", FA_USE, 0);
    addButton("Save", FA_SAVE, 1);
    char t[24]; SB o(t, sizeof(t)); o.s("Profile ").i(idx + 1);
    openForm(FORM_PROF, t);
    S.tab = SCR_SETUP;
}

// Smart beacon tables built into upstream (smartbeacon_utils.cpp): slow rate s, below km/h, fast rate s, above km/h.
// Shown read-only: upstream picks one per profile (Runner / Bike / Car) and has no setting for the numbers.
const uint16_t SB_TAB[3][4] = { { 120, 3, 60, 15 }, { 120, 5, 60, 40 }, { 120, 10, 60, 70 } };

void fmtRate(SB& o, int s) { if (s % 60 == 0) o.i(s / 60).c('m'); else o.i(s).c('s'); }
int  kmhShown(int kmh) { return S.m->settings.imperial ? (kmh * 621 + 500) / 1000 : kmh; }

void formFocus(int i);

void fmtTenths(SB& o, int v) { if (v < 0) { o.c('-'); v = -v; } o.i(v / 10).c('.').i(v % 10); }

const char* const PATH_PRESETS[] = { "WIDE1-1", "WIDE1-1,WIDE2-1", "WIDE2-1", "WIDE2-2", "No path", "Custom" };
const int N_PATH_PRESETS = 6, PATH_CUSTOM = 5, PATH_NONE = 4;

void syncPathPreset() {
    const char* p = S.aEdit.path;
    S.pathPreset = PATH_CUSTOM;
    if (!p[0]) { S.pathPreset = PATH_NONE; return; }
    for (int k = 0; k < PATH_NONE; k++) if (sEqI(p, PATH_PRESETS[k])) { S.pathPreset = (uint8_t)k; return; }
}

void pathPresetPicked() {
    if (S.pathPreset == PATH_CUSTOM) return;
    sCopy(S.aEdit.path, S.pathPreset == PATH_NONE ? "" : PATH_PRESETS[S.pathPreset], sizeof(S.aEdit.path));
}

// Path, beacon timing and the smart beacon tables (S.aEdit must hold the values).
void addBeaconFields() {
    TdAprs& a = S.aEdit;
    {
        syncPathPreset();
        addField(F_INFO, "APRS path: how digipeaters relay you");
        { Field& f = addField(F_ENUM, "Path"); f.e = &S.pathPreset; f.opts = PATH_PRESETS; f.nOpts = N_PATH_PRESETS; }
        addText(F_TEXT, "Path (typed)", a.path, sizeof(a.path));
        addField(F_INFO, "Beaconing");
        { SB o(S.aFixed, sizeof(S.aFixed)); o.i(a.fixedRateMin); }
        { SB o(S.aStand, sizeof(S.aStand)); o.i(a.standingMin); }
        { SB o(S.aCmt, sizeof(S.aCmt)); o.i(a.commentEvery); }
        addText(F_TEXT, "Path", a.path, sizeof(a.path));
        addText(F_NUM, "Fixed rate", S.aFixed, sizeof(S.aFixed), "min");
        addText(F_NUM, "Standing update", S.aStand, sizeof(S.aStand), "min");
        addText(F_NUM, "Comment every", S.aCmt, sizeof(S.aCmt), "beacons");
        { Field& f = addField(F_BOOL, "Altitude in beacon"); f.b = &a.sendAltitude; }
        addField(F_INFO, "Smart beacon: slow rate below, fast above");
        const char* u = S.m->settings.imperial ? " mph" : " km/h";
        for (int k = 0; k < 3; k++) {
            SB o(S.aSb[k], sizeof(S.aSb[k]));
            fmtRate(o, SB_TAB[k][0]); o.s(" <").i(kmhShown(SB_TAB[k][1])).s("   ");
            fmtRate(o, SB_TAB[k][2]); o.s(" >").i(kmhShown(SB_TAB[k][3])).s(u);
            Field& f = addField(F_INFO, SMART_NAMES[k]); f.buf = S.aSb[k];
        }
        {
            const TdProfile& p = S.m->profiles[S.m->settings.profile % TD_MAX_PROFILES];
            SB o(S.aSbNote, sizeof(S.aSbNote));
            o.s("Your profile uses ");
            if (p.smartBeacon) o.s(SMART_NAMES[p.smartSetting % 3]); else o.s("the fixed rate");
            o.s(" (Beacon profiles)");
            addField(F_INFO, S.aSbNote);
        }
    }
}

const char* const BT_PROTOS[] = { "KISS", "TNC2" };

void openAprsForm(uint8_t which) {
    TdAprs& a = S.aEdit;
    a = S.m->aprs;
    sCopy(S.aEmail, S.m->email, sizeof(S.aEmail));
    S.nf = 0;
    int focus = -1;
    if (which == RF_BT) {
        S.btOn = S.m->settings.bluetooth;
        S.btProto = a.btKiss ? 0 : 1;
        { Field& f = addField(F_BOOL, "Bluetooth"); f.b = &S.btOn; }
        { Field& f = addField(F_INFO, "Type"); f.buf = (char*)"BLE"; }
        addField(F_INFO, "ESP32-S3: BLE only, no Classic Bluetooth");
        { Field& f = addField(F_ENUM, "Protocol"); f.e = &S.btProto; f.opts = BT_PROTOS; f.nOpts = 2; }
        addField(F_INFO, "KISS: APRSdroid etc.  TNC2: text apps");
        { Field& f = addField(F_BOOL, "Send GPS (NMEA)"); f.b = &a.btNmea; }
        addText(F_TEXT, "Device name", a.btName, sizeof(a.btName));
        addField(F_INFO, "Protocol and name apply after a restart");
        addButton("Save", FA_SAVE, 1);
        openForm(FORM_BT, "Bluetooth");
    } else if (which == RF_BATT) {
        { SB o(S.aSleep, sizeof(S.aSleep)); o.f(a.battSleepMv / 1000.0f, 2); }
        { SB o(S.aTcorr, sizeof(S.aTcorr)); fmtTenths(o, a.tempCorrTenths); }
        addField(F_INFO, "Battery voltage in your GPS beacon");
        { Field& f = addField(F_BOOL, "Send voltage"); f.b = &a.battSend; }
        { Field& f = addField(F_BOOL, "Send as telemetry"); f.b = &a.battTelemetry; }
        { Field& f = addField(F_BOOL, "On every beacon"); f.b = &a.battAlways; }
        addField(F_INFO, "Low battery protection");
        { Field& f = addField(F_BOOL, "Sleep when low"); f.b = &a.battMonitor; }
        addText(F_NUM, "Sleep below", S.aSleep, sizeof(S.aSleep), "V");
        addField(F_INFO, "Sensor (BME280 / BMP280 / BME680 / SHTC3)");
        { Field& f = addField(F_BOOL, "Sensor fitted"); f.b = &a.telActive; }
        { Field& f = addField(F_BOOL, "Send telemetry"); f.b = &a.telSend; }
        addText(F_NUM, "Temp correction", S.aTcorr, sizeof(S.aTcorr), "\x7f" "C");
        addButton("Save", FA_SAVE, 1);
        openForm(FORM_BATT, "Battery & telemetry");
    } else {
        if (sEqI(a.winlinkPass, "NOPASS")) a.winlinkPass[0] = 0;
        addText(F_TEXT, "Email", S.aEmail, sizeof(S.aEmail));
        addField(F_INFO, "Used by {EMAIL} and Email my position");
        addText(F_TEXT, "Winlink password", a.winlinkPass, sizeof(a.winlinkPass));
        S.f[S.nf - 1].secret = true;
        addField(F_INFO, "Answers the Winlink login challenge");
        addButton("Save", FA_SAVE, 1);
        openForm(FORM_ACCT, "Email & Winlink");
        if (which == RF_WINLINK) focus = 2;
    }
    S.tab = SCR_SETUP;
    if (focus < 0) { focus = 0; while (focus < S.nf - 1 && S.f[focus].type == F_INFO) focus++; }
    formFocus(focus);
}

void openProfiles() {
    S.profSel = S.m->settings.profile < S.m->nProfiles ? S.m->settings.profile : 0;
    S.screen = SCR_PROFILES;
    S.tab = SCR_SETUP;
    S.pop = POP_NONE;
    S.dirty = true;
}

void backToSettings() { S.screen = SCR_SETUP; S.tab = SCR_SETUP; S.dirty = true; }

void leaveForm() {
    if (S.formKind == FORM_SC) {
        uint8_t ret = S.menuReturnScreen <= SCR_NEWMSG ? S.menuReturnScreen : SCR_HOME;
        S.screen = ret;
        S.tab = ret <= SCR_SETUP ? ret : SCR_MSGS;
        int sel = S.scIdx >= 0 && S.scIdx < S.m->nShortcuts ? S.scIdx : S.m->nShortcuts;
        openShortcutMenu(sel);
    } else if (S.formKind == FORM_PROF) {
        openProfiles();
    } else if (S.formKind == FORM_THEME) {
        applyTheme(S.m);            // drop unsaved live edits
        backToSettings();
    } else {
        backToSettings();
    }
    S.dirty = true;
}

int fieldH(const Field& f) {
    if (f.type == F_PREVIEW) return 62;
    return f.type == F_BUTTON ? 38 : (f.type == F_INFO && !f.buf ? 22 : 30);
}

void formEnsureVisible() {
    int top = 0;
    for (int k = 0; k < S.fFocus; k++) top += fieldH(S.f[k]);
    int h = fieldH(S.f[S.fFocus]);
    int view = LIST_B - LIST_Y;
    if (top < S.fScroll) S.fScroll = top;
    if (top + h > S.fScroll + view) S.fScroll = top + h - view;
    if (S.fScroll < 0) S.fScroll = 0;
}

void formFocus(int i) {
    if (i < 0 || i >= S.nf) return;
    S.fFocus = i;
    formEnsureVisible();
    S.dirty = true;
}

void formMove(int d) {
    int i = S.fFocus + d;
    while (i >= 0 && i < S.nf && (S.f[i].type == F_INFO || S.f[i].type == F_PREVIEW)) i += d;
    if (i >= 0 && i < S.nf) formFocus(i);
}

int formTotalH() { int h = 0; for (int k = 0; k < S.nf; k++) h += fieldH(S.f[k]); return h; }

// ------------------------------------------------------------------ theme editor
const char* PRESET_NAMES[N_THEMES];

void reapplyTheme() {
    if (S.screen == SCR_FORM && S.formKind == FORM_THEME) applyThemeStruct(S.thEdit);
    else applyTheme(S.m);
}

void themeEdited(const Field* f) {
    if (f && f->e == &S.thEdit.preset) loadPreset(S.thEdit, S.thEdit.preset);
    applyThemeStruct(S.thEdit);
    S.dirty = true;
}

void addColor(const char* label, uint32_t* c) { Field& f = addField(F_COLOR, label); f.col = c; }

void openThemeEditor() {
    S.thEdit = S.m->theme;
    if (!S.thEdit.valid) loadPreset(S.thEdit, S.m->settings.theme);
    for (int k = 0; k < N_THEMES; k++) PRESET_NAMES[k] = PRESETS[k].name;
    TdTheme& t = S.thEdit;
    S.nf = 0;
    addField(F_PREVIEW, nullptr);
    { Field& f = addField(F_ENUM, "Start from"); f.e = &t.preset; f.opts = PRESET_NAMES; f.nOpts = N_THEMES; }
    addColor("Background", &t.bg);
    { Field& f = addField(F_BOOL, "Gradient"); f.b = &t.gradient; }
    addColor("Gradient to", &t.bg2);
    addColor("Bars", &t.bar);
    addColor("Cards", &t.card);
    addColor("Accent", &t.accent);
    addColor("Text", &t.text);
    addColor("Secondary text", &t.dim);
    { Field& f = addField(F_SLIDER, "Round corners"); f.e = &t.radius; f.lo = 0; f.hi = 14; }
    { Field& f = addField(F_BOOL, "Card outlines"); f.b = &t.outline; }
    addButton("Save theme", FA_SAVE, 1);
    addButton("Reset to preset", FA_RESET, 0);
    openForm(FORM_THEME, "Theme");
    S.fFocus = 1;
    S.tab = SCR_SETUP;
    applyThemeStruct(S.thEdit);
}

// Colour picker: hue / saturation / brightness, or type a hex code. Applied live.
const int CP_X = 6, CP_Y = 100, CP_W = 308, CP_H = 104, CP_TX = CP_X + 92, CP_TW = 168;

void rgbToHsv(uint32_t c, int& h, int& s, int& v) {
    int r = (int)((c >> 16) & 255), g = (int)((c >> 8) & 255), b = (int)(c & 255);
    int mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    int mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    int d = mx - mn;
    v = (mx * 100 + 127) / 255;
    s = mx ? (d * 100 + mx / 2) / mx : 0;
    if (!d) { h = -1; return; }
    if (mx == r) h = (60 * (g - b) / d + 360) % 360;
    else if (mx == g) h = 60 * (b - r) / d + 120;
    else h = 60 * (r - g) / d + 240;
}

uint32_t hsvToRgb(int h, int s, int v) {
    h = ((h % 360) + 360) % 360;
    int V = v * 255 / 100, C = V * s / 100;
    int seg = h / 60, f = h % 60;
    int X = C * ((seg & 1) ? (60 - f) : f) / 60, m = V - C;
    int r = 0, g = 0, b = 0;
    switch (seg) {
        case 0: r = C; g = X; break;
        case 1: r = X; g = C; break;
        case 2: g = C; b = X; break;
        case 3: g = X; b = C; break;
        case 4: r = X; b = C; break;
        default: r = C; b = X; break;
    }
    return ((uint32_t)(r + m) << 16) | ((uint32_t)(g + m) << 8) | (uint32_t)(b + m);
}

void fmtHex(char* o, uint32_t c) {
    static const char HEX[] = "0123456789ABCDEF";
    o[0] = '#';
    for (int k = 0; k < 6; k++) o[1 + k] = HEX[(c >> (20 - 4 * k)) & 15];
    o[7] = 0;
}

int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c = sUp(c);
    return (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
}

void colorFromTarget() { int h; rgbToHsv(*S.cpTarget, h, S.cpS, S.cpV); if (h >= 0) S.cpH = h; }

void openColor(Field& f) {
    S.cpTarget = f.col; S.cpOrig = *f.col; S.cpLabel = f.label;
    S.cpH = 0; colorFromTarget();
    S.cpRow = 0; S.cpHexN = 0;
    int top = 0;
    for (int k = 0; k < S.fFocus; k++) top += fieldH(S.f[k]);
    int maxS = formTotalH() - (LIST_B - LIST_Y);
    S.fScroll = top < maxS ? top : maxS;     // keep the row being edited above the picker
    if (S.fScroll < 0) S.fScroll = 0;
    S.pop = POP_COLOR;
    S.dirty = true;
}

void colorApply() { *S.cpTarget = hsvToRgb(S.cpH, S.cpS, S.cpV); themeEdited(nullptr); }

void colorClose(bool keep) {
    if (!keep) *S.cpTarget = S.cpOrig;
    S.pop = POP_NONE;
    S.cpHexN = 0;
    themeEdited(nullptr);
    formEnsureVisible();
}

void colorKey(uint8_t ch) {
    if (ch == TDK_ENTER) { colorClose(true); return; }
    if (ch == TDK_ESC) { colorClose(false); return; }
    if (ch == TDK_BACKSPACE) { if (S.cpHexN) S.cpHexN--; S.dirty = true; return; }
    if (hexVal((char)ch) < 0) return;
    S.cpHex[S.cpHexN++] = sUp((char)ch);
    if (S.cpHexN == 6) {
        uint32_t c = 0;
        for (int k = 0; k < 6; k++) c = (c << 4) | (uint32_t)hexVal(S.cpHex[k]);
        *S.cpTarget = c;
        S.cpHexN = 0;
        colorFromTarget();
        themeEdited(nullptr);
    }
    S.dirty = true;
}

int  cpMax(int row) { return row == 0 ? 359 : 100; }
int& cpVal(int row) { return row == 0 ? S.cpH : (row == 1 ? S.cpS : S.cpV); }

void colorDir(uint8_t dir) {
    if (dir == TDB_UP) { if (S.cpRow > 0) S.cpRow--; S.dirty = true; return; }
    if (dir == TDB_DOWN) { if (S.cpRow < 2) S.cpRow++; S.dirty = true; return; }
    int& v = cpVal(S.cpRow);
    v += (dir == TDB_RIGHT ? 1 : -1) * (S.cpRow == 0 ? 6 : 4);
    if (S.cpRow == 0) v = (v + 360) % 360;
    else if (v < 0) v = 0;
    else if (v > 100) v = 100;
    colorApply();
}

// Touch on a slider row: returns true when it hit one.
bool colorSlide(int x, int y) {
    for (int r = 0; r < 3; r++) {
        int ty = CP_Y + 32 + r * 18;
        if (y >= ty - 2 && y < ty + 16 && x >= CP_TX - 8 && x <= CP_TX + CP_TW + 8) {
            int v = (x - CP_TX) * cpMax(r) / CP_TW;
            if (v < 0) v = 0;
            if (v > cpMax(r)) v = cpMax(r);
            S.cpRow = r;
            cpVal(r) = v;
            colorApply();
            return true;
        }
    }
    return false;
}

void colorTap(int x, int y) {
    if (x < CP_X || x > CP_X + CP_W || y < CP_Y || y > CP_Y + CP_H) { colorClose(true); return; }
    if (y < CP_Y + 30 && x >= CP_X + CP_W - 60) { colorClose(true); return; }
    colorSlide(x, y);
}

// Variable picker for the quick-message editor (inserts into the Message field).
void openVarPicker() { S.pop = POP_VARS; S.menuSel = 0; S.menuScroll = 0; S.dirty = true; }

void insertVar(int id) {
    S.pop = POP_NONE;
    S.dirty = true;
    if (id < 0) return;
    Field& f = S.f[2];
    int n = sLen(f.buf), tl = sLen(VARS[id].tok);
    if (n + tl < f.cap) for (int k = 0; k <= tl; k++) f.buf[n + k] = VARS[id].tok[k];
    else toast("Message is full");
    formFocus(2);
}

void formSave(bool useAfter);

void fieldCycle(Field& f, int dir) {
    if (f.type == F_SLIDER) {
        int v = *f.e + dir;
        if (v < f.lo) v = f.lo;
        if (v > f.hi) v = f.hi;
        *f.e = (uint8_t)v;
    } else if (f.type == F_BOOL) *f.b = !*f.b;
    else if (f.type == F_ENUM) *f.e = (uint8_t)((*f.e + f.nOpts + dir) % f.nOpts);
    else if (f.type == F_CHAR && f.cycle) {
        int n = sLen(f.cycle), at = 0;
        for (int k = 0; k < n; k++) if (f.cycle[k] == f.buf[0]) { at = k; break; }
        f.buf[0] = f.cycle[(at + n + dir) % n];
        f.buf[1] = 0;
    }
    if (S.formKind == FORM_THEME) themeEdited(&f);
    if (f.e == &S.pathPreset) pathPresetPicked();
    S.dirty = true;
}

void fieldActivate() {
    Field& f = S.f[S.fFocus];
    switch (f.type) {
        case F_BOOL: case F_ENUM: case F_CHAR: fieldCycle(f, 1); break;
        case F_COLOR: openColor(f); break;
        case F_BUTTON:
            if (f.action == FA_SAVE) formSave(false);
            else if (f.action == FA_USE) formSave(true);
            else if (f.action == FA_VARS) openVarPicker();
            else if (f.action == FA_RESET) { loadPreset(S.thEdit, S.thEdit.preset); themeEdited(nullptr); toast("Preset restored"); }
            else if (f.action == FA_DELETE && S.formKind == FORM_SC && S.scIdx >= 0) confirm(CONF_SC_DELETE);
            break;
        default: formMove(1); break;    // text: next field
    }
}

bool keyAllowed(const Field& f, char c) {
    switch (f.type) {
        case F_CALL: return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
        case F_NUM:  return (c >= '0' && c <= '9') || c == '.' || c == '-';
        case F_CHAR: return c > 32 && c < 127;
        case F_TEXT: return c >= 32 && c < 127 && c != '|' && c != '~';
        default: return false;
    }
}

void formKey(uint8_t ch) {
    Field& f = S.f[S.fFocus];
    if (ch == TDK_ENTER) { fieldActivate(); return; }
    if (ch == TDK_ESC) { leaveForm(); toast("Not saved"); return; }
    bool textual = f.type == F_TEXT || f.type == F_CALL || f.type == F_NUM || f.type == F_CHAR;
    if (ch == TDK_BACKSPACE) {
        if (textual) { int n = sLen(f.buf); if (n) f.buf[n - 1] = 0; }
        if (f.buf == S.aEdit.path) syncPathPreset();
        S.dirty = true;
        return;
    }
    if (!textual) {
        if (ch == ' ') fieldActivate();
        return;
    }
    char c = (char)ch;
    if (f.type == F_CALL || f.buf == S.aEdit.path) c = sUp(c);
    if (!keyAllowed(f, c)) return;
    if (f.type == F_CHAR) { f.buf[0] = c; f.buf[1] = 0; S.dirty = true; return; }
    int n = sLen(f.buf);
    if (n < f.cap - 1) { f.buf[n] = c; f.buf[n + 1] = 0; }
    if (f.buf == S.aEdit.path) syncPathPreset();
    S.dirty = true;
}

bool validCall(const char* c) {
    bool letter = false, digit = false;
    int n = sLen(c);
    if (n < 3) return false;
    for (int k = 0; k < n; k++) {
        if (c[k] >= 'A' && c[k] <= 'Z') letter = true;
        else if (c[k] >= '0' && c[k] <= '9') digit = true;
        else if (c[k] != '-') return false;
    }
    return letter && digit && c[0] != '-' && c[n - 1] != '-';
}

void formError(int field, const char* msg) { toast(msg); formFocus(field); }

int fieldOf(const void* p) {
    for (int k = 0; k < S.nf; k++) if ((const void*)S.f[k].buf == p || (const void*)S.f[k].e == p) return k;
    return 0;
}

// Checks the beaconing fields of the radio page into S.aEdit. false = an error was shown.
bool validateBeacon() {
    TdAprs& a = S.aEdit;
    uint32_t v;
    for (char* p = a.path; *p; p++) {
        *p = sUp(*p);
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '-' || *p == ',')) { formError(fieldOf(a.path), "Path like WIDE1-1 or WIDE1-1,WIDE2-1"); return false; }
    }
    if (!parseFixed(S.aFixed, 0, 999, v) || v < 5) { formError(fieldOf(S.aFixed), "Fixed rate: 5 min or more"); return false; }
    a.fixedRateMin = (uint16_t)v;
    if (!parseFixed(S.aStand, 0, 999, v) || v < 15) { formError(fieldOf(S.aStand), "Standing update: 15 min or more"); return false; }
    a.standingMin = (uint16_t)v;
    if (!parseFixed(S.aCmt, 0, 999, v)) { formError(fieldOf(S.aCmt), "Comment every: number of beacons"); return false; }
    a.commentEvery = (uint16_t)v;
    return true;
}

void formSave(bool useAfter) {
    TdModel& m = *S.m;
    if (S.formKind == FORM_RADIO) {
        static const uint32_t BWS[] = { 7800, 10400, 15600, 20800, 31250, 41700, 62500, 125000, 250000, 500000 };
        uint32_t hz, sf, cr, bw;
        if (!parseFixed(S.rfFreq, 6, 9999, hz) || hz < 430000000u || hz > 440000000u) { formError(fieldOf(S.rfFreq), "Frequency: 430.000 - 440.000 MHz"); return; }
        if (!parseFixed(S.rfSf, 0, 99, sf) || sf < 7 || sf > 12) { formError(fieldOf(S.rfSf), "Spreading factor: 7 to 12"); return; }
        if (!parseFixed(S.rfCr, 0, 99, cr) || cr < 5 || cr > 8) { formError(fieldOf(S.rfCr), "Coding rate: 5 to 8 (4/5 - 4/8)"); return; }
        bool okBw = parseFixed(S.rfBw, 3, 999, bw);
        if (okBw) {
            okBw = false;
            for (unsigned k = 0; k < sizeof(BWS) / sizeof(BWS[0]); k++) if (BWS[k] == bw) okBw = true;
        }
        if (!okBw) { formError(fieldOf(S.rfBw), "Bandwidth: 7.8 10.4 .. 125 250 500"); return; }
        if (!validateBeacon()) return;
        if (hz == m.radioFreqHz && sf == m.radioSf && cr == m.radioCr && bw == m.radioBwHz) {   // LoRa unchanged: no second confirmation
            m.aprs = S.aEdit;
            saveAprs();
            backToSettings();
            toast("Beaconing saved");
            return;
        }
        S.rfNewHz = hz; S.rfNewSf = (uint8_t)sf; S.rfNewCr = (uint8_t)cr; S.rfNewBw = bw;
        confirm(CONF_RADIO_APPLY);
        return;
    }
    if (S.formKind == FORM_THEME) {
        m.theme = S.thEdit;
        m.theme.valid = true;
        m.settings.theme = S.thEdit.preset;
        if (S.h && S.h->themeChanged) S.h->themeChanged(&m.theme);
        changed(TDS_THEME);
        toast("Theme saved");
        leaveForm();
        return;
    }
    if (S.formKind == FORM_BT) {
        TdAprs& a = S.aEdit;
        if (!a.btName[0]) { formError(fieldOf(a.btName), "Give the device a name"); return; }
        bool restart = (S.btProto == 0) != m.aprs.btKiss || a.btNmea != m.aprs.btNmea || !sEqI(a.btName, m.aprs.btName);
        a.btKiss = S.btProto == 0;
        m.aprs = a;
        saveAprs();
        if (S.btOn != m.settings.bluetooth) toggleBool(TDS_BLUETOOTH);
        toast(restart ? "Saved: applies after a restart" : "Saved");
        leaveForm();
        return;
    }
    if (S.formKind == FORM_BATT || S.formKind == FORM_ACCT) {
        TdAprs& a = S.aEdit;
        uint32_t v;
        if (S.formKind == FORM_BATT) {
            if (!parseFixed(S.aSleep, 2, 9, v) || v < 250 || v > 370) { formError(fieldOf(S.aSleep), "Sleep below: 2.50 to 3.70 V"); return; }
            a.battSleepMv = (uint16_t)(v * 10);
            const char* t = S.aTcorr;
            bool neg = *t == '-';
            if (neg) t++;
            if (!parseFixed(t, 1, 9, v) || v > 50) { formError(fieldOf(S.aTcorr), "Temp correction: -5.0 to 5.0"); return; }
            a.tempCorrTenths = (int16_t)(neg ? -(int)v : (int)v);
        } else {
            if (S.aEmail[0]) {
                bool at = false, dot = false, bad = false;
                for (const char* p = S.aEmail; *p; p++) { if (*p == '@') at = true; else if (*p == '.' && at) dot = true; else if (*p == ' ') bad = true; }
                if (!at || !dot || bad) { formError(0, "Email like name@example.com"); return; }
            }
            for (const char* p = a.winlinkPass; *p; p++) if (*p == ' ') { formError(2, "No spaces in the password"); return; }
            if (!a.winlinkPass[0]) sCopy(a.winlinkPass, "NOPASS", sizeof(a.winlinkPass));    // upstream's "not set"
            sCopy(m.email, S.aEmail, sizeof(m.email));
        }
        m.aprs = a;
        saveAprs();
        toast("Saved");
        leaveForm();
        return;
    }
    if (S.formKind == FORM_SC) {
        TdShortcut& e = S.scEdit;
        if (!e.to[0]) { formError(1, "Add who it goes to"); return; }
        if (!e.text[0]) { formError(2, "Add the message text"); return; }
        if (!e.label[0]) sCopy(e.label, e.to, sizeof(e.label));
        if (S.scIdx < 0) {
            if (m.nShortcuts >= TD_MAX_SHORTCUTS) { toast("List is full"); return; }
            S.scIdx = m.nShortcuts++;
        }
        m.shortcuts[S.scIdx] = e;
        saveShortcuts();
        toast("Quick message saved");
        leaveForm();
        return;
    }
    TdProfile& p = S.profEdit;
    if (!validCall(p.callsign)) { formError(0, "Callsign like M0ABC-7"); return; }
    p.symbol = S.fSym[0] ? S.fSym[0] : '[';
    p.overlay = S.fOvl[0] ? S.fOvl[0] : '/';
    m.profiles[S.profIdx] = p;
    if (S.h && S.h->profileChanged) S.h->profileChanged((uint8_t)S.profIdx, &m.profiles[S.profIdx]);
    if (useAfter || m.settings.profile == S.profIdx) useProfile(S.profIdx);
    else toast("Profile saved");
    leaveForm();
}

// ------------------------------------------------------------------ actions
void back() {
    if (S.pop == POP_COLOR) { colorClose(false); return; }
    if (S.pop == POP_SCACT) { S.pop = POP_MENU; S.dirty = true; return; }
    if (S.pop == POP_CONFIRM && S.confirmId == CONF_SC_DELETE && S.screen != SCR_FORM) { S.pop = POP_MENU; S.dirty = true; return; }
    if (S.pop) { S.pop = POP_NONE; S.dirty = true; return; }
    if (S.editing) { S.editing = false; S.dirty = true; return; }
    if (S.screen == SCR_THREAD && S.tab == SCR_ALERTS) { S.screen = SCR_ALERTS; S.dirty = true; return; }   // opened from an alert
    if (S.screen == SCR_THREAD || S.screen == SCR_NEWMSG) { S.screen = SCR_MSGS; S.tab = SCR_MSGS; S.dirty = true; return; }
    if (S.screen == SCR_FORM) { leaveForm(); return; }
    if (S.screen == SCR_PROFILES) { backToSettings(); return; }
    if (S.screen == SCR_FIND) { S.screen = SCR_NEAR; S.tab = SCR_NEAR; S.dirty = true; return; }
    if (S.screen != SCR_HOME) gotoTab(SCR_HOME);
}

void sendBeacon() {
    if (S.h && S.h->sendBeacon) S.h->sendBeacon();
    toast("Beacon queued");
}

void sendCompose() {
    if (!S.compose[0] || !S.peer[0]) return;
    TdMessage* mm = addMsg(S.peer, S.compose, true);
    bool ok = (S.h && S.h->sendMessage) ? S.h->sendMessage(S.peer, S.compose) : false;
    if (!ok) mm->state = TDM_FAILED;
    S.compose[0] = 0;
    S.threadScroll = 0;
    S.dirty = true;
}

void startLocking() {
    S.lockingAt = nowMs() | 1u;
    S.pop = POP_NONE;
    S.editing = false;
    S.dirty = true;
}

void doLock() {
    S.lockingAt = 0;
    S.locked = true;
    S.pop = POP_NONE;
    S.lockWakeUntil = nowMs() + 3000;
    playSound(SE_LOCK);
    logLine("UI: locked");
    S.dirty = true;
}

void doUnlock() {
    S.locked = false;
    S.lastInput = nowMs();
    S.lastKbActivity = nowMs();
    setScreen(true);
    playSound(SE_UNLOCK);
    toast("Unlocked");
    logLine("UI: unlocked");
    S.dirty = true;
}

void lockedWake(uint32_t forMs) {
    uint32_t until = nowMs() + forMs;
    if ((int32_t)(until - S.lockWakeUntil) > 0) S.lockWakeUntil = until;
    setScreen(true);
    S.dirty = true;
}

void cycleLockView(int dir) {
    TdSettings& s = S.m->settings;
    s.lockView = (uint8_t)((s.lockView % LV_COUNT + LV_COUNT + dir) % LV_COUNT);
    if (S.h && S.h->settingChanged) S.h->settingChanged(&s, TDS_LOCKVIEW);
    S.dirty = true;
}

void pickShortcut(int i) {
    const TdShortcut& sc = S.m->shortcuts[i];
    char text[TD_MSG_LEN + 1];
    int miss = expandTemplate(sc.text, text, sizeof(text));
    char peer[10];
    sCopy(peer, sc.to, sizeof(peer));
    S.pop = POP_NONE;
    openThread(peer);
    sCopy(S.compose, text, sizeof(S.compose));
    toast(miss == 0 ? "Check it, then Enter to send" : (miss == 1 ? "No GPS fix: position left out" : "Some values n/a, left out"));
}

void menuActivate(int i) {
    if (S.pop == POP_VARS) { insertVar(varAt(i)); return; }
    if (i < S.m->nShortcuts) pickShortcut(i);
    else openShortcutForm(-1);
}

void openShortcutActions(int i) {
    if (i < 0 || i >= S.m->nShortcuts) return;
    S.menuSel = i;
    S.pop = POP_SCACT;
    S.popSel = 0;
    S.dirty = true;
}

int listCount(int scr) {
    int tmp[TD_MAX_MSGS > TD_MAX_NOTIF ? TD_MAX_MSGS : TD_MAX_NOTIF];
    switch (scr) {
        case SCR_HOME: return 2;
        case SCR_MSGS: return 1 + conversations(tmp, TD_MAX_MSGS);
        case SCR_NEAR: return stationOrder(tmp);
        case SCR_ALERTS: return notifOrder(tmp);
        case SCR_SETUP: return N_ROWS;
        default: return 0;
    }
}

int listRowH(int scr) { return scr == SCR_MSGS ? 38 : 36; }

void ensureVisible(int scr) {
    int sel = S.sel[scr];
    int top, h;
    if (scr == SCR_SETUP) { top = rowY(sel); h = ROWS[sel].type == R_HDR ? HDR_H : ROW_H; }
    else { top = sel * listRowH(scr); h = listRowH(scr); }
    int view = LIST_B - LIST_Y;
    if (scr == SCR_SETUP && sel > 0 && ROWS[sel - 1].type == R_HDR) { top -= HDR_H; h += HDR_H; }
    if (top < S.scroll[scr]) S.scroll[scr] = top;
    if (top + h > S.scroll[scr] + view) S.scroll[scr] = top + h - view;
    if (S.scroll[scr] < 0) S.scroll[scr] = 0;
}

void clampScroll(int scr) {
    int total = scr == SCR_SETUP ? rowsHeight() : listCount(scr) * listRowH(scr);
    int maxS = total - (LIST_B - LIST_Y);
    if (maxS < 0) maxS = 0;
    if (S.scroll[scr] > maxS) S.scroll[scr] = maxS;
    if (S.scroll[scr] < 0) S.scroll[scr] = 0;
}

void moveSel(int scr, int d) {
    int n = listCount(scr);
    if (n <= 0) return;
    int s = S.sel[scr] + d;
    if (scr == SCR_SETUP) {
        while (s >= 0 && s < n && ROWS[s].type == R_HDR) s += d;
    }
    if (s < 0 || s >= n) return;
    S.sel[scr] = s;
    ensureVisible(scr);
    S.dirty = true;
}

void activateRow(int r) {
    if (r < 0 || r >= N_ROWS) return;
    const Row& row = ROWS[r];
    switch (row.type) {
        case R_BOOL:
            if (row.id == TDS_DIGI && !S.m->settings.digipeater) confirm(CONF_DIGI);    // turning it on transmits: ask first
            else toggleBool(row.id);
            break;
        case R_ENUM: cycleEnum(row.id, 1); break;
        case R_SLIDER: S.editing = !S.editing; break;
        case R_RADIO: confirm(CONF_RADIO_ENTER); break;
        case R_PROFILES: openProfiles(); break;
        case R_THEME: openThemeEditor(); break;
        case R_FORM: openAprsForm(row.id); break;
        case R_ACTION:
            if (row.id == ACT_TESTSOUND) { playSound(SE_MSG); kbFlash(); }
            else if (row.id == ACT_WEBSETUP) confirm(CONF_WEB1);
            break;
        default: break;
    }
    S.dirty = true;
}

void activateList(int scr) {
    int idx[TD_MAX_MSGS > TD_MAX_NOTIF ? TD_MAX_MSGS : TD_MAX_NOTIF];
    int sel = S.sel[scr];
    switch (scr) {
        case SCR_HOME:
            if (sel == 0) sendBeacon(); else openNewMsg();
            break;
        case SCR_MSGS: {
            if (sel == 0) { openNewMsg(); break; }
            int n = conversations(idx, TD_MAX_MSGS);
            if (sel - 1 < n) openThread(S.m->msgs[idx[sel - 1]].peer);
            break;
        }
        case SCR_NEAR: {
            int n = stationOrder(idx);
            if (sel < n) showStationPopup(S.m->stations[idx[sel]].call);
            break;
        }
        case SCR_ALERTS: {
            int n = notifOrder(idx);
            if (sel < n) {              // opening an alert removes just that one; the others stay
                TdNotif& nn = S.m->notifs[idx[sel]];
                char ref[sizeof(nn.ref)]; sCopy(ref, nn.ref, sizeof(ref));
                uint8_t kind = nn.kind;
                nn.used = false;
                int left = notifOrder(idx);
                if (S.sel[SCR_ALERTS] >= left && left > 0) S.sel[SCR_ALERTS] = left - 1;
                clampScroll(SCR_ALERTS);
                if (kind == TDN_MESSAGE && ref[0]) { openThread(ref); S.tab = SCR_ALERTS; }   // back returns to Alerts
                else if (kind == TDN_STATION && ref[0] && findStation(ref)) showStationPopup(ref);
            }
            break;
        }
        case SCR_SETUP: activateRow(sel); break;
        default: break;
    }
    S.dirty = true;
}

void popupActivate(int b) {
    uint8_t p = S.pop;
    if (p == POP_MENU || p == POP_VARS) { menuActivate(S.menuSel); return; }
    if (p == POP_COLOR) { colorClose(true); return; }
    if (p == POP_SCACT) {
        if (b == 0) openShortcutForm(S.menuSel);
        else confirm(CONF_SC_DELETE);
        return;
    }
    if (p == POP_CONFIRM) {
        uint8_t id = S.confirmId;
        S.pop = POP_NONE;
        if (id == CONF_SC_DELETE) {
            bool inForm = S.screen == SCR_FORM;
            if (b == 1) {
                int i = inForm ? S.scIdx : S.menuSel;
                deleteShortcut(i);
                toast("Quick message deleted");
                if (inForm) { S.scIdx = -1; leaveForm(); }
                else openShortcutMenu(i < S.m->nShortcuts ? i : S.m->nShortcuts);
            } else if (!inForm) {
                S.pop = POP_MENU;
            }
        } else if (b == 1) {
            if (id == CONF_CONV_DELETE) {
                deleteConversation(S.popRef);
                int idx[TD_MAX_MSGS];
                int n = conversations(idx, TD_MAX_MSGS);
                if (S.sel[SCR_MSGS] > n) S.sel[SCR_MSGS] = n;
                clampScroll(SCR_MSGS);
                char t[40]; SB o(t, sizeof(t)); o.s("Deleted chat with ").s(S.popRef);
                toast(t);
                logLine("UI: conversation deleted");
            }
            else if (id == CONF_DIGI) { toggleBool(TDS_DIGI); toast("Digipeater on until restart"); }
            else if (id == CONF_WEB1) confirm(CONF_WEB2);
            else if (id == CONF_WEB2) {
                toast("Restarting into web setup");
                logLine("UI: web setup requested after double confirmation");
                if (S.h && S.h->startWebSetup) S.h->startWebSetup();
            }
            else if (id == CONF_RADIO_ENTER) openRadioForm();
            else if (id == CONF_RADIO_APPLY) {
                S.m->radioFreqHz = S.rfNewHz;
                S.m->radioSf = S.rfNewSf;
                S.m->radioCr = S.rfNewCr;
                S.m->radioBwHz = S.rfNewBw;
                if (S.h && S.h->setRadio) S.h->setRadio(S.rfNewHz, S.rfNewSf, S.rfNewCr, S.rfNewBw);
                S.m->aprs = S.aEdit;        // path and beaconing from the same page
                saveAprs();
                backToSettings();
                toast("Radio & beaconing saved");
                logLine("UI: radio settings changed after double confirmation");
            }
        }
        S.dirty = true;
        return;
    }
    if (b == 0) {
        char ref[10];
        sCopy(ref, S.popRef, sizeof(ref));
        S.pop = POP_NONE;
        openThread(ref);
    } else {
        S.pop = POP_NONE;
    }
    S.dirty = true;
}

// ------------------------------------------------------------------ drawing helpers
void drawBattery(int x, int y) {
    const TdModel& m = *S.m;
    uint16_t col = m.battPct > 40 ? C_OK : (m.battPct > 15 ? C_WARN : C_BAD);
    if (m.charging) col = C_ACCENT;
    G->roundRect(x, y, 20, 10, 2, C_DIM);
    G->fillRect(x + 20, y + 3, 2, 4, C_DIM);
    int w = (m.battPct * 16 + 50) / 100;
    if (w > 0) G->fillRect(x + 2, y + 2, w, 6, col);
    if (m.charging) {
        G->fillTriangle(x + 11, y + 1, x + 7, y + 6, x + 12, y + 5, C_TEXT);
        G->fillTriangle(x + 9, y + 5, x + 14, y + 4, x + 9, y + 9, C_TEXT);
    }
}

void drawBt(int x, int y, uint16_t c) {
    G->line(x + 3, y, x + 3, y + 10, c);
    G->line(x + 3, y, x + 6, y + 3, c);
    G->line(x + 6, y + 3, x, y + 8, c);
    G->line(x + 3, y + 10, x + 6, y + 7, c);
    G->line(x + 6, y + 7, x, y + 2, c);
}

void drawEnvelope(int x, int y, uint16_t c) {
    G->rect(x, y, 13, 9, c);
    G->line(x, y, x + 6, y + 5, c);
    G->line(x + 12, y, x + 6, y + 5, c);
}

void drawPin(int x, int y, uint16_t c, uint16_t hole) {
    G->fillCircle(x + 5, y + 4, 4, c);
    G->fillTriangle(x + 2, y + 6, x + 8, y + 6, x + 5, y + 12, c);
    G->fillCircle(x + 5, y + 4, 1, hole);
}

void drawPadlock(int x, int y, uint16_t c, uint16_t bg) {   // 12 x 15
    G->circle(x + 6, y + 6, 5, c);
    G->circle(x + 6, y + 6, 4, c);
    G->fillRoundRect(x, y + 6, 12, 9, 2, c);
    G->fillCircle(x + 6, y + 10, 1, bg);
}

void drawTick(int x, int y, uint16_t c) {       // 9 x 7, two pixels thick
    for (int k = 0; k < 2; k++) {
        G->line(x, y + 3 + k, x + 3, y + 6 + k, c);
        G->line(x + 3, y + 6 + k, x + 9, y + k, c);
    }
}

void drawBadge(int x, int y, int n) {
    if (n <= 0) return;
    char t[6]; SB o(t, sizeof(t));
    if (n > 9) o.s("9+"); else o.i(n);
    int w = G->textWidth(tdFont12, t) + 8;
    if (w < 15) w = 15;
    G->fillRoundRect(x - w / 2, y, w, 15, 7, C_BAD);
    G->text(tdFont12, t, x, y + 1, C_WHITE, TD_CENTER);
}

// Arrow from the centre pointing at deg (0 = up / north).
void drawArrow(int cx, int cy, int r, float deg, uint16_t c) {
    int tx = cx + iround(sinDeg(deg) * r), ty = cy - iround(cosDeg(deg) * r);
    int lx = cx + iround(sinDeg(deg + 140) * r * 0.65f), ly = cy - iround(cosDeg(deg + 140) * r * 0.65f);
    int rx = cx + iround(sinDeg(deg - 140) * r * 0.65f), ry = cy - iround(cosDeg(deg - 140) * r * 0.65f);
    G->fillTriangle(tx, ty, lx, ly, cx, cy, c);
    G->fillTriangle(tx, ty, rx, ry, cx, cy, c);
}

void drawCompassRing(int cx, int cy, int r) {
    G->circle(cx, cy, r, C_LINE);
    for (int k = 0; k < 8; k++) {
        float a = k * 45.0f;
        int in = k % 2 ? 2 : 4;
        G->line(cx + iround(sinDeg(a) * (r - in)), cy - iround(cosDeg(a) * (r - in)),
                cx + iround(sinDeg(a) * r), cy - iround(cosDeg(a) * r), k == 0 ? C_ACCENT : C_FAINT);
    }
}

// Logo: a map pin broadcasting, (( o )) - APRS position over radio.
void drawLogo(int cx, int cy) {
    int hy = cy - 8;
    G->arcSide(cx, hy, 24, 3, 1, C_ACCENT);
    G->arcSide(cx, hy, 24, 3, -1, C_ACCENT);
    G->arcSide(cx, hy, 33, 3, 1, C_ACC_DK);
    G->arcSide(cx, hy, 33, 3, -1, C_ACC_DK);
    G->fillCircle(cx, hy, 13, C_ACCENT);
    G->fillTriangle(cx - 11, hy + 6, cx + 11, hy + 6, cx, hy + 26, C_ACCENT);
    G->fillCircle(cx, hy, 5, bgAt(hy));
}

void drawTabIcon(int t, int cx, int cy, uint16_t c) {
    switch (t) {
        case SCR_HOME:
            G->fillTriangle(cx - 8, cy - 1, cx + 8, cy - 1, cx, cy - 8, c);
            G->fillRect(cx - 6, cy - 1, 12, 8, c);
            G->fillRect(cx - 2, cy + 2, 4, 5, C_BAR);
            break;
        case SCR_MSGS:
            G->fillRoundRect(cx - 8, cy - 7, 16, 11, 3, c);
            G->fillTriangle(cx - 5, cy + 3, cx, cy + 3, cx - 5, cy + 8, c);
            break;
        case SCR_NEAR:
            G->circle(cx, cy, 8, c);
            G->circle(cx, cy, 4, c);
            G->fillCircle(cx, cy, 1, c);
            G->line(cx, cy, cx + 6, cy - 6, c);
            break;
        case SCR_ALERTS:
            G->fillCircle(cx, cy - 2, 5, c);
            G->fillRect(cx - 5, cy - 2, 10, 6, c);
            G->fillRect(cx - 7, cy + 3, 14, 2, c);
            G->fillCircle(cx, cy + 7, 1, c);
            break;
        default: {
            for (int k = 0; k < 8; k++) {
                float a = k * 45.0f;
                G->fillCircle(cx + iround(cosDeg(a) * 7.0f), cy + iround(sinDeg(a) * 7.0f), 2, c);
            }
            G->fillCircle(cx, cy, 6, c);
            G->fillCircle(cx, cy, 2, C_BAR);
            break;
        }
    }
}

void drawCard(int x, int y, int w, int h, const char* title) {
    G->fillRoundRect(x, y, w, h, R_CARD, C_CARD);
    if (T_OUTLINE) G->roundRect(x, y, w, h, R_CARD, C_EDGE);
    if (title) G->text(tdFont12, title, x + 9, y + 5, C_DIM);
}

void drawButton(int x, int y, int w, int h, const char* label, bool focused, uint8_t style) {   // 0 plain, 1 primary, 2 danger
    uint16_t bg = style == 1 ? C_ACC_DK : (style == 2 ? tdRGB(150, 40, 34) : C_SEL);
    uint16_t fg = style ? (style == 2 ? C_WHITE : C_ON_ACC) : C_TEXT;
    G->fillRoundRect(x, y, w, h, R_CARD, bg);
    if (focused) { G->roundRect(x, y, w, h, R_CARD, C_ACCENT); G->roundRect(x + 1, y + 1, w - 2, h - 2, R_CARD ? R_CARD - 1 : 0, C_ACCENT); }
    G->text(tdFont14, label, x + w / 2, y + (h - tdFont14.line) / 2 + 1, fg, TD_CENTER);
}

void drawScreenHeader(const char* title, bool backArrow, const char* right) {
    int x = 10;
    if (backArrow) {
        G->line(x + 6, CONTENT_Y + 6, x, CONTENT_Y + 12, C_TEXT);
        G->line(x, CONTENT_Y + 12, x + 6, CONTENT_Y + 18, C_TEXT);
        G->line(x + 7, CONTENT_Y + 6, x + 1, CONTENT_Y + 12, C_TEXT);
        G->line(x + 1, CONTENT_Y + 12, x + 7, CONTENT_Y + 18, C_TEXT);
        x += 18;
    }
    G->text(tdFont18, title, x, CONTENT_Y + 1, C_TEXT);
    if (right) {
        int w = G->textWidth(tdFont12, right) + 16;
        G->fillRoundRect(TD_W - 8 - w, CONTENT_Y + 3, w, 20, 10, C_SEL);
        G->text(tdFont12, right, TD_W - 8 - w / 2, CONTENT_Y + 5, C_ACCENT, TD_CENTER);
    }
}

void drawAvatar(int cx, int cy, const char* call, uint16_t c) {
    G->fillCircle(cx, cy, 13, c);
    char t[3] = { call[0] ? call[0] : '?', 0, 0 };
    G->text(tdFont14, t, cx, cy - 9, C_WHITE, TD_CENTER);
}

uint16_t callColor(const char* call) {
    static const uint16_t cols[] = { tdRGB(31, 111, 120), tdRGB(110, 64, 170), tdRGB(160, 90, 40), tdRGB(40, 120, 70), tdRGB(150, 50, 80), tdRGB(60, 90, 160) };
    unsigned h = 0;
    for (; *call; call++) h = h * 31u + (uint8_t)*call;
    return cols[h % 6u];
}

void selRow(int y, int h) {
    G->fillRect(0, y, TD_W, h, C_SEL);
    G->fillRect(0, y, 3, h, C_ACCENT);
}

int wrap(const TdFont& f, const char* s, int maxW, int* starts, int* lens, int maxLines) {
    int n = 0, i = 0, len = sLen(s);
    while (i < len && n < maxLines) {
        int lineStart = i, w = 0, lastSpace = -1, k = i;
        while (k < len) {
            const TdGlyph* g = TdGfx::glyph(f, (uint8_t)s[k]);
            int adv = g ? g->adv : 0;
            if (w + adv > maxW && k > lineStart) break;
            if (s[k] == ' ') lastSpace = k;
            w += adv;
            k++;
        }
        int end = k;
        if (k < len && lastSpace > lineStart) end = lastSpace;
        starts[n] = lineStart;
        lens[n] = end - lineStart;
        n++;
        i = end;
        while (i < len && s[i] == ' ') i++;
    }
    return n;
}

void textN(const TdFont& f, const char* s, int len, int x, int y, uint16_t c) {
    char tmp[TD_MSG_LEN + 4];
    if (len > (int)sizeof(tmp) - 1) len = (int)sizeof(tmp) - 1;
    for (int k = 0; k < len; k++) tmp[k] = s[k];
    tmp[len] = 0;
    G->text(f, tmp, x, y, c);
}

void progressBar(int x, int y, int w, int h, int pct) {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    G->fillRoundRect(x, y, w, h, h / 2, C_LINE);
    int fw = w * pct / 100;
    if (fw > 0) G->fillRoundRect(x, y, fw < h ? h : fw, h, h / 2, C_ACCENT);
}

// Ring of dots, the first `lit` of `n` lit (clockwise from the top).
void dotRing(int cx, int cy, int r, int n, int lit, uint16_t on, uint16_t off) {
    for (int k = 0; k < n; k++) {
        float a = k * 360.0f / n;
        G->fillCircle(cx + iround(sinDeg(a) * r), cy - iround(cosDeg(a) * r), 2, k < lit ? on : off);
    }
}

// ------------------------------------------------------------------ status bar
int drawStatusIcons(int x, int y) {
    const TdModel& m = *S.m;
    if (m.hasBattery) {
        char b[6]; SB ob(b, sizeof(b)); ob.i(m.battPct).c('%');
        int w = G->textWidth(tdFont12, b);
        G->text(tdFont12, b, x - w, y + 2, C_DIM);
        x -= w + 26;
        drawBattery(x, y + 4);
        x -= 8;
    }
    if (m.settings.bluetooth) { x -= 7; drawBt(x, y + 3, m.btConnected ? C_ACCENT : C_FAINT); x -= 8; }
    {
        char s[4]; SB os(s, sizeof(s)); os.i(m.sats);
        int w = G->textWidth(tdFont12, s);
        G->text(tdFont12, s, x - w, y + 2, m.gpsFix ? C_TEXT : C_WARN);
        x -= w + 12;
        drawPin(x, y + 2, m.gpsFix ? C_OK : C_WARN, C_BAR);
        x -= 6;
    }
    if (m.txActive) {               // transmitting: red TX light beside the GPS icon
        x -= 24;
        G->fillRoundRect(x, y + 1, 22, 15, 4, tdRGB(214, 40, 40));
        G->text(tdFont12, "TX", x + 11, y + 2, C_WHITE, TD_CENTER);
        x -= 6;
    }
    if (unreadMsgs()) { x -= 14; drawEnvelope(x, y + 5, C_ACCENT); x -= 4; }
    return x;
}

void drawStatusBar() {
    const TdModel& m = *S.m;
    G->fillRect(0, 0, TD_W, STATUS_H, C_BAR);
    G->hLine(0, STATUS_H, TD_W, C_LINE);
    int xl = G->text(tdFont14, m.callsign, 8, 2, C_TEXT) + 8;
    int xr = drawStatusIcons(TD_W - 6, 2) - 6;

    LocalTime t = localTime();
    char tm[8], d1[16], d2[8];
    if (t.valid) {
        SB o(tm, sizeof(tm)); o.i(t.h, 2).c(':').i(t.mi, 2);
        SB a(d1, sizeof(d1)); a.s(DAY_SHORT[t.wd]).c(' ').i(t.d).s(ordinal(t.d));
        SB b(d2, sizeof(d2)); b.i(t.d).s(ordinal(t.d));
    } else {
        sCopy(tm, "--:--", sizeof(tm)); d1[0] = 0; d2[0] = 0;
    }
    const int GAP = 9;      // clear space between the date and the time
    const char* pre = d1;
    int tw = G->textWidth(tdFont14, tm);
    if (G->textWidth(tdFont12, d1) + GAP + tw > xr - xl) pre = d2;
    if (G->textWidth(tdFont12, pre) + GAP + tw > xr - xl) pre = "";
    int total = G->textWidth(tdFont12, pre) + (pre[0] ? GAP : 0) + tw;
    int x = xl + (xr - xl - total) / 2;
    if (x < xl) x = xl;
    x = G->text(tdFont12, pre, x, 4, C_DIM) + (pre[0] ? GAP : 0);
    G->text(tdFont14, tm, x, 2, t.valid ? C_TEXT : C_FAINT);
}

void drawTabBar() {
    static const char* const labels[] = { "Home", "Msgs", "Near", "Alerts", "Setup" };
    G->fillRect(0, TABBAR_Y, TD_W, TD_H - TABBAR_Y, C_BAR);
    G->hLine(0, TABBAR_Y, TD_W, C_LINE);
    for (int t = 0; t < 5; t++) {
        int cx = t * 64 + 32;
        bool act = S.tab == t;
        uint16_t c = act ? C_ACCENT : C_DIM;
        if (act) G->fillRect(t * 64 + 14, TABBAR_Y + 1, 36, 2, C_ACCENT);
        drawTabIcon(t, cx, TABBAR_Y + 11, c);
        G->text(tdFont12, labels[t], cx, TABBAR_Y + 18, c, TD_CENTER);
    }
    drawBadge(3 * 64 + 44, TABBAR_Y + 3, notifCount());
}

// ------------------------------------------------------------------ screens
void drawHome() {
    const TdModel& m = *S.m;
    const bool imp = m.settings.imperial, ft = m.settings.altFeet;
    char t[48];

    drawCard(6, 28, 152, 82, "POSITION");
    if (m.gpsFix) {
        SB o(t, sizeof(t)); fmtLocator(o, m.lat, m.lon);
        G->text(tdFont18, t, 15, 44, C_TEXT);
        SB p(t, sizeof(t));
        p.f(m.lat < 0 ? -m.lat : m.lat, 4).c(m.lat < 0 ? 'S' : 'N').c(' ').f(m.lon < 0 ? -m.lon : m.lon, 4).c(m.lon < 0 ? 'W' : 'E');
        G->text(tdFont12, t, 15, 70, C_DIM);
        SB a(t, sizeof(t));
        a.s("Alt ").i((long)(ft ? m.altM * 3.28084f : m.altM)).s(ft ? " ft" : " m").s("   ").i(m.sats).s(" sats");
        G->text(tdFont12, t, 15, 88, C_DIM);
    } else {
        G->text(tdFont18, "No GPS fix", 15, 44, C_WARN);
        SB o(t, sizeof(t)); o.s("Searching... ").i(m.sats).s(" sats");
        G->text(tdFont12, t, 15, 70, C_DIM);
        G->text(tdFont12, "Beacons wait for a fix", 15, 88, C_FAINT);
    }

    drawCard(162, 28, 152, 82, "MOTION");
    {
        float sp = imp ? m.speedKmh * 0.621371f : m.speedKmh;
        SB o(t, sizeof(t)); o.i((long)(sp + 0.5f));
        int x = G->text(tdFont28, t, 171, 46, m.gpsFix ? C_TEXT : C_FAINT);
        G->text(tdFont12, imp ? "mph" : "km/h", x + 4, 62, C_DIM);
        int cx = 286, cy = 70, r = 19;
        drawCompassRing(cx, cy, r);
        if (m.gpsFix && m.speedKmh >= 1.0f) {
            drawArrow(cx, cy, 15, m.courseDeg, C_ACCENT);
            SB c(t, sizeof(t)); c.s(compass((int)m.courseDeg)).c(' ').i((long)m.courseDeg, 3).c('\x7f');
            G->text(tdFont12, t, 171, 88, C_DIM);
        } else {
            G->fillCircle(cx, cy, 3, C_FAINT);
            G->text(tdFont12, "Stationary", 171, 88, C_FAINT);
        }
    }

    drawCard(6, 114, 308, 52, "LAST HEARD");
    {
        const TdStation* st = lastHeard();
        if (st) {
            G->text(tdFont18, st->call, 15, 132, C_TEXT);
            SB o(t, sizeof(t)); fmtDist(o, st->distM);
            if (st->bearing >= 0) o.c(' ').s(compass(st->bearing));
            G->text(tdFont14, t, 305, 125, C_TEXT, TD_RIGHT);
            SB a(t, sizeof(t)); fmtAgoSfx(a, st->heardAtS);
            G->text(tdFont12, t, 305, 145, C_DIM, TD_RIGHT);
        } else {
            G->text(tdFont14, "Nothing heard yet", 15, 134, C_FAINT);
        }
    }

    {
        SB o(t, sizeof(t));
        if (m.lastBeaconS) { o.s("Beaconed "); fmtAgoSfx(o, m.lastBeaconS); }
        else o.s("No beacon sent yet");
        G->text(tdFont12, t, 10, 172, C_DIM);
        SB n(t, sizeof(t));
        if (m.nextBeaconS >= 0) n.s("Next in ").i(m.nextBeaconS).s("s"); else n.s(m.gpsFix ? "Next: waiting" : "Next: after GPS fix");
        n.s(m.smartBeacon ? ", smart" : "");
        G->text(tdFont12, t, 10, 188, C_FAINT);
    }
    drawButton(150, 172, 78, 30, "Beacon", S.sel[SCR_HOME] == 0, 1);
    drawButton(234, 172, 80, 30, "Message", S.sel[SCR_HOME] == 1, 0);
}

void listClip() { G->setClip(0, LIST_Y, TD_W, LIST_B - LIST_Y); }

void drawMsgs() {
    int unread = unreadMsgs();
    drawScreenHeader("Messages", false, unread ? "unread" : nullptr);
    int idx[TD_MAX_MSGS];
    int n = conversations(idx, TD_MAX_MSGS);
    const int RH = 38;
    listClip();
    int y = LIST_Y - S.scroll[SCR_MSGS];
    if (S.sel[SCR_MSGS] == 0) selRow(y, RH);
    G->fillCircle(24, y + RH / 2, 13, C_ACC_DK);
    G->text(tdFont18, "+", 24, y + RH / 2 - 12, C_ON_ACC, TD_CENTER);
    G->text(tdFont14, "New message", 46, y + 3, C_ACCENT);
    G->text(tdFont12, "hold for quick messages", 46, y + 20, C_FAINT);
    y += RH;
    for (int k = 0; k < n; k++, y += RH) {
        if (y > LIST_B || y + RH < LIST_Y) continue;
        const TdMessage& mm = S.m->msgs[idx[k]];
        if (S.sel[SCR_MSGS] == k + 1) selRow(y, RH);
        drawAvatar(24, y + RH / 2, mm.peer, callColor(mm.peer));
        int un = convUnread(mm.peer);
        G->text(tdFont14, mm.peer, 46, y + 3, C_TEXT);
        char pv[80]; SB p(pv, sizeof(pv));
        if (mm.outgoing) p.s("You: ");
        p.s(mm.text);
        G->textFit(tdFont12, pv, 46, y + 20, 214, un ? C_TEXT : C_DIM);
        char ag[8]; SB a(ag, sizeof(ag)); fmtAgo(a, mm.atS);
        G->text(tdFont12, ag, 310, y + 4, C_DIM, TD_RIGHT);
        if (un) G->fillCircle(304, y + 26, 4, C_ACCENT);
        G->hLine(46, y + RH - 1, TD_W - 46, C_LINE);
    }
    if (!n) G->text(tdFont12, "No messages yet", 160, LIST_Y + RH + 20, C_FAINT, TD_CENTER);
    else if ((n + 1) * RH < LIST_B - LIST_Y - 16) G->text(tdFont12, "Hold a chat to delete it", 160, LIST_Y + (n + 1) * RH - S.scroll[SCR_MSGS] + 6, C_FAINT, TD_CENTER);
    G->clearClip();
}

bool drawAprsSymbol(char table, char code, int x, int y);

// Symbol icon centred on (cx, cy), or a coloured avatar when the station sent no known symbol.
void drawStationIcon(const TdStation& st, int cx, int cy) {
    if (st.symCode && drawAprsSymbol(st.symTable ? st.symTable : '/', st.symCode, cx - 12, cy - 12)) return;
    drawAvatar(cx, cy, st.call, callColor(st.call));
}

// ---- Friend Finder: one station. Radar on the left (heading-up while we have a course, else
// north-up), locator arrow and details on the right. Tap the screen to step through the ranges.
const int FF_CX = 78, FF_CY = 128, FF_R = 66, FF_ZOOMS = 7;
const int32_t FF_RANGE_MI[FF_ZOOMS] = { 8047, 4828, 3219, 1609, 500, 100, 50 };
const char* const FF_RANGE_MIT[FF_ZOOMS] = { "5 mi", "3 mi", "2 mi", "1 mi", "500 m", "100 m", "50 m" };
const int32_t FF_RANGE_KM[FF_ZOOMS] = { 5000, 3000, 2000, 1000, 500, 100, 50 };
const char* const FF_RANGE_KMT[FF_ZOOMS] = { "5 km", "3 km", "2 km", "1 km", "500 m", "100 m", "50 m" };

const int32_t* ffRanges() { return S.m->settings.imperial ? FF_RANGE_MI : FF_RANGE_KM; }

uint8_t ffFitZoom(int32_t d) {          // the closest range that still shows the station
    const int32_t* t = ffRanges();
    for (int k = FF_ZOOMS - 1; k >= 0; k--) if (t[k] >= d + d / 10) return (uint8_t)k;
    return 0;
}

// Our heading: GPS course while moving, held for 30 s after stopping. The T-Deck Plus has no
// compass sensor, so standing still gives north-up.
bool ffHeading(float& hdg) {
    uint32_t n = nowMs();
    if (S.m->gpsFix && S.m->speedKmh >= 1.0f) { S.ffHdg = S.m->courseDeg; S.ffHdgAt = n | 1u; }
    if (S.ffHdgAt && n - S.ffHdgAt < 30000) { hdg = S.ffHdg; return true; }
    hdg = 0.0f;
    return false;
}

void openFinder(const char* call) {
    const TdStation* st = findStation(call);
    if (!st) return;
    sCopy(S.ffCall, call, sizeof(S.ffCall));
    S.ffZoom = st->distM >= 0 ? ffFitZoom(st->distM) : 0;
    S.screen = SCR_FIND;               // the Near tab stays lit
    S.pop = POP_NONE;
    S.dirty = true;
}

void ffZoom(int d, bool wrap) {         // d +1 = closer in (smaller range)
    int z = S.ffZoom + d;
    if (z >= FF_ZOOMS) z = wrap ? 0 : FF_ZOOMS - 1;
    if (z < 0) z = wrap ? FF_ZOOMS - 1 : 0;
    S.ffZoom = (uint8_t)z;
    S.dirty = true;
}

void ffPoint(float rel, float r, int& x, int& y) {
    x = FF_CX + iround(sinDeg(rel) * r);
    y = FF_CY - iround(cosDeg(rel) * r);
}

void drawFinder() {
    TdStation* st = findStation(S.ffCall);
    bool imp = S.m->settings.imperial;
    int32_t range = ffRanges()[S.ffZoom];
    drawScreenHeader("Friend Finder", true, (imp ? FF_RANGE_MIT : FF_RANGE_KMT)[S.ffZoom]);
    float hdg; bool hUp = ffHeading(hdg);
    bool pos = st && st->distM >= 0 && st->bearing >= 0;
    float rel = pos ? (float)st->bearing - hdg : 0.0f;
    while (rel > 180.0f) rel -= 360.0f;
    while (rel < -180.0f) rel += 360.0f;

    // scope
    G->fillCircle(FF_CX, FF_CY, FF_R, C_CARD);
    G->circle(FF_CX, FF_CY, FF_R / 3, C_LINE);
    G->circle(FF_CX, FF_CY, FF_R * 2 / 3, C_LINE);
    G->circle(FF_CX, FF_CY, FF_R, C_EDGE);
    G->hLine(FF_CX - FF_R, FF_CY, 2 * FF_R, C_LINE);
    G->vLine(FF_CX, FF_CY - FF_R, 2 * FF_R, C_LINE);
    {   int nx, ny; ffPoint(-hdg, FF_R, nx, ny);             // north turns with us
        G->fillCircle(nx, ny, 7, C_CARD);
        G->text(tdFont12, "N", nx, ny - 7, C_ACCENT, TD_CENTER); }
    for (int k = 0; k < TD_MAX_STATIONS; k++) {              // everyone else, faint
        const TdStation& o = S.m->stations[k];
        if (!o.used || &o == st || o.distM < 0 || o.bearing < 0 || o.distM > range) continue;
        int ox, oy; ffPoint((float)o.bearing - hdg, (float)o.distM * FF_R / range, ox, oy);
        G->fillCircle(ox, oy, 2, C_FAINT);
    }
    if (hUp) drawArrow(FF_CX, FF_CY, 9, 0.0f, C_ACCENT);
    else G->fillCircle(FF_CX, FF_CY, 4, C_ACCENT);
    bool beyond = false;
    if (pos) {
        float r = (float)st->distM * FF_R / range;
        int x, y;
        if (r > FF_R - 6) {                                  // off the scale: a marker on the rim
            beyond = r > FF_R;
            ffPoint(rel, FF_R - 6, x, y);
            if (beyond) drawArrow(x, y, 11, rel, C_WARN);
            else { G->circle(x, y, 14, C_ACCENT); drawStationIcon(*st, x, y); }
        } else {
            ffPoint(rel, r, x, y);
            G->circle(x, y, 14, C_ACCENT);
            G->circle(x, y, 15, C_ACCENT);
            drawStationIcon(*st, x, y);
        }
    }

    // details
    const int PX = 152, PW = 162;
    drawCard(PX, 52, PW, 152, nullptr);
    char t[48];
    if (!st) {
        G->text(tdFont14, S.ffCall, PX + 10, 62, C_TEXT);
        G->text(tdFont12, "No longer in the Near list", PX + 10, 84, C_FAINT);
        return;
    }
    drawStationIcon(*st, PX + 20, 70);
    G->textFit(tdFont14, st->call, PX + 38, 62, PW - 44, C_TEXT);
    const int CX = PX + 36, CY = 124, CR = 30;               // locator
    G->fillCircle(CX, CY, CR, C_SEL);
    G->circle(CX, CY, CR, C_LINE);
    {   int nx = CX + iround(sinDeg(-hdg) * (CR - 1)), ny = CY - iround(cosDeg(-hdg) * (CR - 1));
        G->fillCircle(nx, ny, 3, C_ACCENT); }
    if (pos) drawArrow(CX, CY, CR - 4, rel, beyond ? C_WARN : C_ACCENT);
    else G->text(tdFont14, "?", CX, CY - 9, C_FAINT, TD_CENTER);
    const int TX = PX + 74;
    if (pos) {
        SB d(t, sizeof(t)); fmtDist(d, st->distM);
        G->textFit(tdFont18, t, TX, 96, PW - 78, C_TEXT);
        SB r(t, sizeof(t));
        int a = iround(rel < 0 ? -rel : rel);
        if (!hUp) r.s(compass(st->bearing)).c(' ').i(st->bearing, 3).c('\x7f');
        else if (a <= 15) r.s("Ahead");
        else if (a >= 165) r.s("Behind");
        else r.s(rel > 0 ? "Right " : "Left ").i(a).c('\x7f');
        G->text(tdFont14, t, TX, 120, C_ACCENT);
        if (hUp) { SB b(t, sizeof(t)); b.s(compass(st->bearing)).c(' ').i(st->bearing, 3).c('\x7f'); G->text(tdFont12, t, TX, 140, C_DIM); }
    } else {
        G->textFit(tdFont12, "No position yet", TX, 112, PW - 78, C_FAINT);
    }
    SB a(t, sizeof(t)); fmtAgoSfx(a, st->heardAtS); a.s("  ").i(st->rssi).s(" dBm");
    G->textFit(tdFont12, t, PX + 10, 162, PW - 18, C_DIM);
    const char* hint = beyond ? "Further out: tap to zoom" : (hUp ? "Your heading is up" : "North up (not moving)");
    G->textFit(tdFont12, hint, PX + 10, 182, PW - 18, beyond ? C_WARN : C_FAINT);
}

void drawNear() {
    int idx[TD_MAX_STATIONS];
    int n = stationOrder(idx);
    char cnt[12]; SB c(cnt, sizeof(cnt)); c.i(n).s(" heard");
    drawScreenHeader("Nearby", false, cnt);
    const int RH = 36;
    listClip();
    int y = LIST_Y - S.scroll[SCR_NEAR];
    for (int k = 0; k < n; k++, y += RH) {
        if (y > LIST_B || y + RH < LIST_Y) continue;
        const TdStation& st = S.m->stations[idx[k]];
        if (S.sel[SCR_NEAR] == k) selRow(y, RH);
        drawStationIcon(st, 24, y + RH / 2);
        G->text(tdFont14, st.call, 44, y + 2, C_TEXT);
        G->textFit(tdFont12, st.comment[0] ? st.comment : "-", 44, y + 19, 160, C_DIM);
        char t[24]; SB o(t, sizeof(t)); fmtDist(o, st.distM);
        G->text(tdFont14, t, 310, y + 2, C_TEXT, TD_RIGHT);
        SB a(t, sizeof(t));
        if (st.bearing >= 0) a.s(compass(st.bearing)).s("  ");
        fmtAgo(a, st.heardAtS);
        G->text(tdFont12, t, 310, y + 19, C_DIM, TD_RIGHT);
        G->hLine(44, y + RH - 1, TD_W - 44, C_LINE);
    }
    if (!n) {
        G->text(tdFont14, "No stations heard yet", 160, 100, C_FAINT, TD_CENTER);
        G->text(tdFont12, "Stations appear as packets arrive", 160, 122, C_FAINT, TD_CENTER);
    }
    if (n && n * RH < LIST_B - LIST_Y - 16) G->text(tdFont12, "Hold a station for Friend Finder", 160, LIST_Y + n * RH + 6, C_FAINT, TD_CENTER);
    G->clearClip();
}

uint16_t notifColor(uint8_t kind) {
    switch (kind) {
        case TDN_MESSAGE: return tdRGB(22, 92, 100);
        case TDN_STATION: return tdRGB(40, 120, 70);
        case TDN_BATTERY: return tdRGB(150, 60, 50);
        case TDN_GPS: return tdRGB(150, 100, 30);
        case TDN_BT: return tdRGB(50, 80, 160);
        default: return tdRGB(80, 90, 102);
    }
}

void drawAlerts() {
    int idx[TD_MAX_NOTIF];
    int n = notifOrder(idx);
    drawScreenHeader("Alerts", false, n ? "Clear all" : nullptr);
    const int RH = 36;
    listClip();
    int y = LIST_Y - S.scroll[SCR_ALERTS];
    if (!n) G->text(tdFont12, "No alerts", 160, LIST_Y + 20, C_FAINT, TD_CENTER);
    static const char* const glyph[] = { "M", "S", "B", "!", "G", "B", "i" };
    for (int k = 0; k < n; k++, y += RH) {
        if (y > LIST_B || y + RH < LIST_Y) continue;
        const TdNotif& nn = S.m->notifs[idx[k]];
        if (S.sel[SCR_ALERTS] == k) selRow(y, RH);
        const TdStation* ns = (nn.kind == TDN_STATION || nn.kind == TDN_MESSAGE) && nn.ref[0] ? findStation(nn.ref) : nullptr;
        if (!(ns && ns->symCode && drawAprsSymbol(ns->symTable ? ns->symTable : '/', ns->symCode, 12, y + RH / 2 - 12))) {
            G->fillCircle(24, y + RH / 2, 12, notifColor(nn.kind));
            G->text(tdFont14, glyph[nn.kind % 7], 24, y + RH / 2 - 9, C_WHITE, TD_CENTER);
        }
        G->textFit(tdFont14, nn.title, 44, y + 2, 220, C_TEXT);
        G->textFit(tdFont12, nn.body, 44, y + 19, 230, C_DIM);
        char ag[8]; SB a(ag, sizeof(ag)); fmtAgo(a, nn.atS);
        G->text(tdFont12, ag, 310, y + 4, C_DIM, TD_RIGHT);
        if (nn.unread) G->fillCircle(304, y + 26, 4, C_ACCENT);
        G->hLine(44, y + RH - 1, TD_W - 44, C_LINE);
    }
    G->clearClip();
}

void drawSetup() {
    drawScreenHeader("Settings", false, S.editing ? "< adjust >" : nullptr);
    listClip();
    int y = LIST_Y - S.scroll[SCR_SETUP];
    char t[40];
    for (int r = 0; r < N_ROWS; r++) {
        const Row& row = ROWS[r];
        int h = row.type == R_HDR ? HDR_H : ROW_H;
        if (y > LIST_B || y + h < LIST_Y) { y += h; continue; }
        if (row.type == R_HDR) {
            G->text(tdFont12, row.label, 12, y + 6, C_ACCENT);
            y += h;
            continue;
        }
        bool sel = S.sel[SCR_SETUP] == r;
        if (sel) selRow(y, h);
        bool grey = row.type == R_INFO || row.type == R_RADIO;
        G->text(tdFont14, row.label, 12, y + 4, grey ? C_DIM : C_TEXT);
        switch (row.type) {
            case R_BOOL: {
                bool on = settingBool(row.id);
                G->fillRoundRect(272, y + 5, 36, 16, 8, on ? C_ACCENT : C_LINE);
                G->fillCircle(on ? 299 : 281, y + 13, 6, C_WHITE);
                break;
            }
            case R_ENUM: {
                SB o(t, sizeof(t)); settingValueText(row.id, o);
                G->text(tdFont12, t, 306, y + 6, C_ACCENT, TD_RIGHT);
                break;
            }
            case R_THEME: {     // live swatch, then "Edit >"
                int ex = 292 - G->textWidth(tdFont12, "Edit");
                G->text(tdFont12, "Edit", 292, y + 6, C_ACCENT, TD_RIGHT);
                G->text(tdFont14, ">", 306, y + 4, C_DIM, TD_RIGHT);
                int sx = ex - 54;
                G->fillRoundRect(sx, y + 5, 46, 16, 8, C_BG2);
                G->roundRect(sx, y + 5, 46, 16, 8, C_EDGE);
                G->fillCircle(sx + 10, y + 13, 4, C_CARD);
                G->fillCircle(sx + 23, y + 13, 4, C_TEXT);
                G->fillCircle(sx + 36, y + 13, 4, C_ACCENT);
                break;
            }
            case R_SLIDER: {
                int v, lo, hi, st;
                sliderInfo(row.id, v, lo, hi, st);
                int x0 = 168, w = 96;
                int fw = (v - lo) * w / (hi - lo);
                G->fillRoundRect(x0, y + 11, w, 4, 2, C_LINE);
                G->fillRoundRect(x0, y + 11, fw > 2 ? fw : 2, 4, 2, C_ACCENT);
                G->fillCircle(x0 + fw, y + 13, (sel && S.editing) ? 7 : 5, sel && S.editing ? C_ACCENT : C_TEXT);
                SB o(t, sizeof(t));
                if (row.id == TDS_VOLUME) o.i(v); else o.i((v * 100 + 127) / 255).c('%');
                G->text(tdFont12, t, 312, y + 6, C_DIM, TD_RIGHT);
                break;
            }
            case R_RADIO: {
                SB o(t, sizeof(t));
                o.s(radioRegion(S.m->radioFreqHz, S.m->radioSf, S.m->radioCr)).c(' ');
                fmtRadio(o, S.m->radioFreqHz, S.m->radioSf, S.m->radioCr);
                G->text(tdFont12, t, 292, y + 6, C_FAINT, TD_RIGHT);
                drawPadlock(296, y + 5, C_FAINT, sel ? C_SEL : C_BG);
                break;
            }
            case R_PROFILES:
                G->text(tdFont12, S.m->callsign, 292, y + 6, C_ACCENT, TD_RIGHT);
                G->text(tdFont14, ">", 306, y + 4, C_DIM, TD_RIGHT);
                break;
            case R_INFO: {
                SB o(t, sizeof(t));
                if (row.id == INFO_FW) o.s(S.m->version);
                else if (row.id == INFO_UI) o.s("M7USD");
                else { o.f(S.m->battV, 2).s(" V  "); o.i(S.m->battPct).c('%'); }
                G->text(tdFont12, t, 306, y + 6, C_DIM, TD_RIGHT);
                break;
            }
            case R_ACTION:
                G->text(tdFont14, ">", 306, y + 4, C_DIM, TD_RIGHT);
                break;
            case R_FORM: {
                const TdAprs& a = S.m->aprs;
                SB o(t, sizeof(t));
                bool faint = false;
                if (row.id == RF_BT) {
                    if (S.m->settings.bluetooth) o.s("BLE, ").s(a.btKiss ? "KISS" : "TNC2"); else { o.s("off"); faint = true; }
                }
                else if (row.id == RF_EMAIL) { if (S.m->email[0]) o.s(S.m->email); else { o.s("not set"); faint = true; } }
                else if (row.id == RF_WINLINK) {
                    bool set = a.winlinkPass[0] && !sEqI(a.winlinkPass, "NOPASS");
                    o.s(set ? "set" : "not set"); faint = !set;
                } else { o.s(a.battSend ? "voltage sent" : "voltage off"); if (a.telActive) o.s(", sensor"); }
                fitText(t, 292 - 12 - G->textWidth(tdFont14, row.label) - 14);
                G->text(tdFont12, t, 292, y + 6, faint ? C_FAINT : C_DIM, TD_RIGHT);
                G->text(tdFont14, ">", 306, y + 4, C_DIM, TD_RIGHT);
                break;
            }
            default: break;
        }
        y += h;
    }
    G->clearClip();
}

// APRS symbol image from tdui_symbols.h at (x, y), 24 x 24. sheet: 0 primary, 1 alternate, 2 overlay characters.
bool drawSymbolImg(int sheet, char code, int x, int y) {
    int i = (uint8_t)code - 0x21;
    if (i < 0 || i >= 94) return false;
    uint32_t o = TD_SYM_OFF[sheet][i];
    if (o == 0xFFFFFFFFu) return false;
    const uint8_t* p = TD_SYM_DATA + o;
    int n = 0;
    while (n < TD_SYM_SIZE * TD_SYM_SIZE) {
        uint8_t t = *p++;
        if (t < 16) { n += t + 1; continue; }
        uint16_t c = (uint16_t)(p[0] | (p[1] << 8));
        p += 2;
        uint8_t a = (uint8_t)((t >> 4) * 17);
        int px = x + n % TD_SYM_SIZE, py = y + n / TD_SYM_SIZE;
        if (a == 255) G->pixel(px, py, c); else G->blendPixel(px, py, c, a);
        n++;
    }
    return true;
}

// table '/' primary, '\' alternate, anything else = alternate symbol with that overlay character.
bool drawAprsSymbol(char table, char code, int x, int y) {
    bool alt = table != '/';
    if (!drawSymbolImg(alt ? 1 : 0, code, x, y)) return false;
    if (alt && table != '\\') drawSymbolImg(2, table, x, y);
    return true;
}

void drawProfiles() {
    drawScreenHeader("Beacon profiles", true, nullptr);
    const int RH = 44;
    for (int i = 0; i < S.m->nProfiles; i++) {
        const TdProfile& p = S.m->profiles[i];
        int y = LIST_Y + i * RH;
        if (S.profSel == i) selRow(y, RH);
        G->fillRoundRect(10, y + 7, 30, 30, 8, C_CARD);
        G->roundRect(10, y + 7, 30, 30, 8, C_EDGE);
        char sym[3] = { p.overlay ? p.overlay : '/', p.symbol ? p.symbol : '[', 0 };
        if (!drawAprsSymbol(sym[0], sym[1], 13, y + 10)) G->text(tdFont14, sym, 25, y + 13, C_ACCENT, TD_CENTER);
        G->text(tdFont18, p.callsign, 50, y + 3, C_TEXT);
        char t[64]; SB o(t, sizeof(t));
        if (p.label[0]) o.s(p.label).s(" - ");
        o.s(symbolName(p.symbol, p.overlay));
        if (p.smartBeacon) o.s(", smart ").s(SMART_NAMES[p.smartSetting % 3]); else o.s(", fixed rate");
        G->textFit(tdFont12, t, 50, y + 25, 196, C_DIM);
        if (S.m->settings.profile == i) {
            G->fillRoundRect(252, y + 12, 58, 20, 10, C_ACC_DK);
            G->text(tdFont12, "IN USE", 281, y + 14, C_ON_ACC, TD_CENTER);
        }
        G->hLine(50, y + RH - 1, TD_W - 50, C_LINE);
    }
    G->text(tdFont12, "Enter to edit. Saved to your tracker config.", 160, LIST_Y + S.m->nProfiles * RH + 8, C_FAINT, TD_CENTER);
}

void drawThemePreview(int y);

// Cuts t so it fits in maxw pixels (tdFont12), ending in "..".
void fitText(char* t, int maxw) {
    if (G->textWidth(tdFont12, t) <= maxw) return;
    int n = sLen(t);
    int dots = G->textWidth(tdFont12, "..");
    while (n > 0) { t[--n] = 0; if (G->textWidth(tdFont12, t) + dots <= maxw) break; }
    t[n] = '.'; t[n + 1] = '.'; t[n + 2] = 0;
}

void drawFormRow(const Field& f, int y, bool foc) {
    if (f.type == F_PREVIEW) { drawThemePreview(y); return; }
    int h = fieldH(f);
    if (f.type == F_BUTTON) {
        drawButton(10, y + 4, 300, 30, f.label, foc, f.style);
        return;
    }
    if (f.type == F_INFO && !f.buf) {
        G->text(tdFont12, f.label, 12, y + 4, C_FAINT);
        return;
    }
    if (foc) selRow(y, h);
    G->text(tdFont12, f.label, 12, y + 8, foc ? C_TEXT : C_DIM);
    const int bx = 124, bw = 186;
    switch (f.type) {
        case F_BOOL:
            G->fillRoundRect(272, y + 7, 36, 16, 8, *f.b ? C_ACCENT : C_LINE);
            G->fillCircle(*f.b ? 299 : 281, y + 15, 6, C_WHITE);
            break;
        case F_ENUM:
            G->text(tdFont14, "<", bx + 6, y + 6, foc ? C_ACCENT : C_FAINT);
            G->text(tdFont14, f.opts[*f.e % f.nOpts], bx + bw / 2, y + 6, C_TEXT, TD_CENTER);
            G->text(tdFont14, ">", bx + bw - 6, y + 6, foc ? C_ACCENT : C_FAINT, TD_RIGHT);
            break;
        case F_INFO:
            G->text(tdFont14, f.buf, bx + bw - 4, y + 6, C_FAINT, TD_RIGHT);
            break;
        case F_COLOR: {
            G->fillRoundRect(bx, y + 4, 40, 22, 6, c565(*f.col));
            G->roundRect(bx, y + 4, 40, 22, 6, foc ? C_ACCENT : C_EDGE);
            char hx[8]; fmtHex(hx, *f.col);
            G->text(tdFont14, hx, bx + 50, y + 6, C_TEXT);
            G->text(tdFont14, ">", bx + bw - 6, y + 6, C_FAINT, TD_RIGHT);
            break;
        }
        case F_SLIDER: {
            int range = f.hi - f.lo; if (range < 1) range = 1;
            int x0 = bx + 8, w = bw - 50, fw = (*f.e - f.lo) * w / range;
            G->fillRoundRect(x0, y + 13, w, 4, 2, C_LINE);
            G->fillRoundRect(x0, y + 13, fw > 2 ? fw : 2, 4, 2, C_ACCENT);
            G->fillCircle(x0 + fw, y + 15, foc ? 7 : 5, foc ? C_ACCENT : C_TEXT);
            char v[6]; SB o(v, sizeof(v)); o.i(*f.e);
            G->text(tdFont12, v, bx + bw - 4, y + 8, C_DIM, TD_RIGHT);
            break;
        }
        default: {   // text-like: a box
            G->fillRoundRect(bx, y + 3, bw, 24, 6, C_CARD);
            G->roundRect(bx, y + 3, bw, 24, 6, foc ? C_ACCENT : C_EDGE);
            {   // box clip, kept inside the scrolling list so a half-hidden box never draws over the header
                int cy0 = y + 3 > LIST_Y ? y + 3 : LIST_Y;
                int cy1 = y + 27 < LIST_B ? y + 27 : LIST_B;
                G->setClip(bx + 4, cy0, bw - 8, cy1 > cy0 ? cy1 - cy0 : 0);
            }
            int ex;
            if (f.type == F_CHAR) {
                if (f.cycle == SYMBOL_CYCLE && drawAprsSymbol(S.fOvl[0] ? S.fOvl[0] : '/', f.buf[0], bx + 4, y + 3))
                    ex = G->text(tdFont14, f.buf, bx + 32, y + 6, C_FAINT);
                else ex = G->text(tdFont14, f.buf, bx + 8, y + 6, C_TEXT);
                const char* name;
                if (f.cycle && f.cycle[0] == '/') name = f.buf[0] == '/' ? "primary" : (f.buf[0] == '\\' ? "alternate" : "overlay");
                else name = symbolName(f.buf[0], S.fOvl[0]);
                G->text(tdFont12, name, ex + 12, y + 8, C_DIM);
                if (f.cycle) G->text(tdFont12, "< >", bx + bw - 8, y + 8, C_FAINT, TD_RIGHT);
            } else {
                const char* s = f.buf;
                char mask[24];
                if (f.secret && !foc) { int n = 0; for (const char* p = f.buf; *p && n < 20; p++) mask[n++] = '*'; mask[n] = 0; s = mask; }
                int maxw = bw - 16;
                if (f.unit) maxw -= G->textWidth(tdFont12, f.unit) + 6;
                while (*s && G->textWidth(tdFont14, s) > maxw) s++;
                ex = G->text(tdFont14, s, bx + 8, y + 6, C_TEXT);
                if (f.unit) G->text(tdFont12, f.unit, bx + bw - 8, y + 8, C_FAINT, TD_RIGHT);
            }
            if (foc && (nowMs() / 500) % 2) G->vLine(ex + 1, y + 7, 16, C_ACCENT);
            listClip();     // back to the list clip for the rows below
            break;
        }
    }
}

void drawForm() {
    drawScreenHeader(S.fTitle, true, S.formKind == FORM_RADIO ? "careful" : nullptr);
    listClip();
    int y = LIST_Y - S.fScroll;
    for (int i = 0; i < S.nf; i++) {
        int h = fieldH(S.f[i]);
        if (y + h >= LIST_Y && y <= LIST_B) drawFormRow(S.f[i], y, i == S.fFocus);
        y += h;
    }
    G->clearClip();
    int total = formTotalH(), view = LIST_B - LIST_Y;
    if (total > view) {
        int th = view * view / total;
        int ty = LIST_Y + S.fScroll * (view - th) / (total - view);
        G->fillRoundRect(TD_W - 3, ty, 2, th, 1, C_FAINT);
    }
}

void drawCompose(int y, const char* s, int maxLen, bool focused, const char* placeholder) {
    G->fillRoundRect(6, y, 308, 28, R_CARD, C_CARD);
    G->roundRect(6, y, 308, 28, R_CARD, focused ? C_ACCENT : C_LINE);
    bool blink = focused && (nowMs() / 500) % 2;
    const int len = sLen(s);
    if (s[0]) {
        int maxw = 250;
        while (G->textWidth(tdFont14, s) > maxw && *s) s++;
        int ex = G->text(tdFont14, s, 14, y + 5, C_TEXT);
        if (blink) G->vLine(ex + 1, y + 6, 16, C_ACCENT);
    } else {
        G->text(tdFont12, placeholder, 14, y + 7, C_FAINT);
        if (blink) G->vLine(13, y + 6, 16, C_ACCENT);
    }
    if (maxLen) {
        char cnt[10]; SB c(cnt, sizeof(cnt)); c.i(len).c('/').i(maxLen);
        G->text(tdFont12, cnt, 308, y + 7, C_FAINT, TD_RIGHT);
    }
}

void drawThread() {
    drawScreenHeader(S.peer, true, nullptr);
    const TdStation* station = findStation(S.peer);
    if (station) {
        char t[24]; SB o(t, sizeof(t)); fmtDist(o, station->distM);
        G->text(tdFont12, t, 310, CONTENT_Y + 6, C_DIM, TD_RIGHT);
    }
    const int top = LIST_Y, bottom = 172;
    G->setClip(0, top, TD_W, bottom - top);
    int idx[TD_MAX_MSGS], n = 0;
    for (int k = 0; k < TD_MAX_MSGS; k++) if (S.m->msgs[k].used && sEqI(S.m->msgs[k].peer, S.peer)) idx[n++] = k;
    for (int x = 1; x < n; x++) for (int y = x; y > 0 && S.m->msgs[idx[y]].atS > S.m->msgs[idx[y - 1]].atS; y--) {
        int t = idx[y]; idx[y] = idx[y - 1]; idx[y - 1] = t;
    }
    int y = bottom - 4 + S.threadScroll;
    const int maxW = 200;
    for (int k = 0; k < n; k++) {
        const TdMessage& mm = S.m->msgs[idx[k]];
        int ls[6], ln[6];
        int lines = wrap(tdFont14, mm.text, maxW, ls, ln, 6);
        int w = 0;
        for (int l = 0; l < lines; l++) {
            char tmp[TD_MSG_LEN + 1]; int L = ln[l] < TD_MSG_LEN ? ln[l] : TD_MSG_LEN;
            for (int c = 0; c < L; c++) tmp[c] = mm.text[ls[l] + c];
            tmp[L] = 0;
            int tw = G->textWidth(tdFont14, tmp);
            if (tw > w) w = tw;
        }
        int bh = lines * 17 + 10, bw = w + 20;
        int meta = 14;
        y -= bh + meta;
        int bx = mm.outgoing ? TD_W - 10 - bw : 10;
        if (y + bh + meta >= top && y <= bottom) {
            G->fillRoundRect(bx, y, bw, bh, 10, mm.outgoing ? C_ACC_DK : C_CARD);
            for (int l = 0; l < lines; l++) textN(tdFont14, mm.text + ls[l], ln[l], bx + 10, y + 5 + l * 17, mm.outgoing ? C_ON_ACC : C_TEXT);
            char t[32]; SB o(t, sizeof(t));
            if (mm.outgoing) {
                bool acked = mm.state == TDM_ACKED, sent = mm.sentS || acked;
                if (mm.state == TDM_FAILED) o.s("not delivered");
                else if (!sent) o.s("sending...");                           // queued: upstream waits for a quiet channel
                else {
                    o.s(acked ? "received " : "sent ");
                    uint32_t at = acked && mm.ackS ? mm.ackS : mm.sentS;
                    if (!at || !fmtClockAt(o, at)) { if (at) fmtAgoSfx(o, at); }
                }
                uint16_t mc = mm.state == TDM_FAILED ? C_BAD : (acked ? C_OK : C_FAINT);
                int tw = G->textWidth(tdFont12, t);
                int tx = bx + bw - 4 - tw;
                G->text(tdFont12, t, tx, y + bh, mc);
                if (sent && mm.state != TDM_FAILED) {                     // one tick: on air; two: the station confirmed
                    drawTick(tx - 13, y + bh + 4, mc);
                    if (acked) drawTick(tx - 19, y + bh + 4, mc);
                }
            } else {
                fmtAgo(o, mm.atS);
                G->text(tdFont12, t, bx + 4, y + bh, C_FAINT);
            }
        }
        y -= 6;
    }
    if (!n) G->text(tdFont12, "No messages with this station yet", 160, 100, C_FAINT, TD_CENTER);
    G->clearClip();
    drawCompose(176, S.compose, TD_MSG_LEN, true, "Type, Enter to send");
}

void drawNewMsg() {
    drawScreenHeader("New message", true, "quick");
    G->text(tdFont12, "TO", 12, 56, C_DIM);
    G->fillRoundRect(36, 50, 276, 30, 8, C_CARD);
    G->roundRect(36, 50, 276, 30, 8, S.newSel < 0 ? C_ACCENT : C_LINE);
    int ex = G->text(tdFont18, S.toBuf, 46, 54, C_TEXT);
    if (!S.toBuf[0]) G->text(tdFont12, "Callsign-SSID, then Enter", 46, 58, C_FAINT);
    if (S.newSel < 0 && (nowMs() / 500) % 2) G->vLine(ex + 1, 55, 20, C_ACCENT);
    G->text(tdFont12, "OR PICK A STATION HEARD", 12, 88, C_DIM);
    int idx[TD_MAX_STATIONS];
    int n = stationOrder(idx);
    G->setClip(0, 104, TD_W, LIST_B - 104);
    int y = 104;
    for (int k = 0; k < n && y < LIST_B; k++, y += 26) {
        const TdStation& st = S.m->stations[idx[k]];
        if (S.newSel == k) selRow(y, 26);
        G->text(tdFont14, st.call, 12, y + 4, C_TEXT);
        char t[24]; SB o(t, sizeof(t)); fmtDist(o, st.distM);
        G->text(tdFont12, t, 308, y + 6, C_DIM, TD_RIGHT);
    }
    if (!n) G->text(tdFont12, "No stations heard yet", 12, 108, C_FAINT);
    G->clearClip();
}

void drawColorPicker() {
    const int x = CP_X, y = CP_Y, w = CP_W, h = CP_H;
    G->fillRoundRect(x, y, w, h, rPop(), C_CARD);
    G->roundRect(x, y, w, h, rPop(), C_ACCENT);
    uint32_t c = *S.cpTarget;
    G->fillRoundRect(x + 10, y + 7, 30, 20, 5, c565(c));
    G->roundRect(x + 10, y + 7, 30, 20, 5, C_EDGE);
    G->text(tdFont14, S.cpLabel, x + 48, y + 8, C_TEXT);
    char hx[12];
    if (S.cpHexN) { hx[0] = '#'; for (int k = 0; k < S.cpHexN; k++) hx[1 + k] = S.cpHex[k]; hx[1 + S.cpHexN] = '_'; hx[2 + S.cpHexN] = 0; }
    else fmtHex(hx, c);
    G->text(tdFont14, hx, x + w - 64, y + 8, S.cpHexN ? C_ACCENT : C_DIM, TD_RIGHT);
    drawButton(x + w - 56, y + 5, 46, 24, "OK", false, 1);
    static const char* const LBL[] = { "Hue", "Saturation", "Brightness" };
    for (int r = 0; r < 3; r++) {
        int ry = y + 32 + r * 18, ty = ry + 3, mx = cpMax(r);
        G->text(tdFont12, LBL[r], x + 10, ry, r == S.cpRow ? C_ACCENT : C_DIM);
        for (int i = 0; i < CP_TW; i++) {
            int v = i * mx / (CP_TW - 1);
            uint32_t col = r == 0 ? hsvToRgb(v, 100, 100) : (r == 1 ? hsvToRgb(S.cpH, v, S.cpV < 25 ? 25 : S.cpV) : hsvToRgb(S.cpH, S.cpS, v));
            G->vLine(CP_TX + i, ty, 9, c565(col));
        }
        int kx = CP_TX + cpVal(r) * (CP_TW - 1) / mx;
        G->fillRect(kx - 2, ty - 3, 5, 15, C_TEXT);
        G->fillRect(kx - 1, ty - 2, 3, 13, r == S.cpRow ? C_ACCENT : C_CARD);
        char v[8]; SB o(v, sizeof(v)); o.i(cpVal(r));
        if (r == 0) o.c('\x7f'); else o.c('%');
        G->text(tdFont12, v, x + w - 10, ry, C_DIM, TD_RIGHT);
    }
    G->text(tdFont12, "Type a hex code   Enter OK   Esc cancel", x + w / 2, y + 86, C_FAINT, TD_CENTER);
}

void drawThemePreview(int y) {
    const int x = 10, w = 300, h = 54;
    y += 4;
    G->fillRoundRect(x, y, w, h, R_CARD, C_CARD);
    if (T_OUTLINE) G->roundRect(x, y, w, h, R_CARD, C_EDGE);
    G->text(tdFont14, S.m->callsign, x + 12, y + 6, C_TEXT);
    G->text(tdFont12, "Secondary text", x + 12, y + 28, C_DIM);
    G->fillCircle(x + 128, y + 14, 4, C_OK);
    G->fillCircle(x + 142, y + 14, 4, C_WARN);
    G->fillCircle(x + 156, y + 14, 4, C_BAD);
    G->fillRoundRect(x + 120, y + 28, 30, 14, 7, C_ACCENT);
    G->fillCircle(x + 143, y + 35, 5, C_WHITE);
    G->fillRoundRect(x + 158, y + 28, 30, 14, 7, C_LINE);
    G->fillCircle(x + 165, y + 35, 5, C_WHITE);
    drawButton(x + w - 94, y + 12, 84, 30, "Button", false, 1);
}

const int POP_X = 20, POP_W = 280, POP_Y = 34, POP_H = 162;

void drawPopButtons(const char* a, const char* b, uint8_t styleB) {
    drawButton(POP_X + 14, POP_Y + POP_H - 40, 120, 30, a, S.popSel == 0, S.pop == POP_CONFIRM ? 0 : 1);
    drawButton(POP_X + POP_W - 134, POP_Y + POP_H - 40, 120, 30, b, S.popSel == 1, styleB);
}

void drawMenu() {
    G->fillRoundRect(MENU_X, MENU_Y, MENU_W, MENU_H, rPop(), C_CARD);
    G->roundRect(MENU_X, MENU_Y, MENU_W, MENU_H, rPop(), C_EDGE);
    bool vars = S.pop == POP_VARS;
    G->text(tdFont12, vars ? "INSERT A VARIABLE" : "QUICK MESSAGES", MENU_X + 14, MENU_Y + 9, C_ACCENT);
    G->text(tdFont12, vars ? "value now" : "hold to edit", MENU_X + MENU_W - 14, MENU_Y + 9, C_FAINT, TD_RIGHT);
    G->hLine(MENU_X + 10, MENU_TOP - 2, MENU_W - 20, C_LINE);
    int n = menuCount();
    G->setClip(MENU_X, MENU_TOP, MENU_W, MENU_VIEW);
    for (int i = 0; i < n; i++) {
        int ry = MENU_TOP + i * MENU_RH - S.menuScroll;
        if (ry + MENU_RH < MENU_TOP || ry > MENU_TOP + MENU_VIEW) continue;
        if (i == S.menuSel) { G->fillRect(MENU_X, ry, MENU_W, MENU_RH, C_SEL); G->fillRect(MENU_X, ry, 3, MENU_RH, C_ACCENT); }
        if (vars) {
            int id = varAt(i);
            if (id < 0) continue;
            G->text(tdFont14, VARS[id].tok, MENU_X + 14, ry + 4, C_ACCENT);
            G->text(tdFont12, VARS[id].desc, MENU_X + 86, ry + 6, C_DIM);
            char v[40]; SB o(v, sizeof(v));
            if (!varValue(id, o)) { SB o2(v, sizeof(v)); o2.s(VARS[id].needs == 1 ? "no fix" : "n/a"); }
            int w = G->textWidth(tdFont12, v);
            if (w > 104) w = 104;
            G->textFit(tdFont12, v, MENU_X + MENU_W - 14 - w, ry + 6, 104, C_FAINT);
        } else if (i < S.m->nShortcuts) {
            const TdShortcut& sc = S.m->shortcuts[i];
            int tw = G->textWidth(tdFont12, sc.to);
            G->textFit(tdFont14, sc.label, MENU_X + 14, ry + 4, MENU_W - 40 - tw, C_TEXT);
            G->text(tdFont12, sc.to, MENU_X + MENU_W - 14, ry + 6, C_FAINT, TD_RIGHT);
        } else {
            G->fillCircle(MENU_X + 22, ry + MENU_RH / 2, 8, C_ACC_DK);
            G->text(tdFont14, "+", MENU_X + 22, ry + 3, C_ON_ACC, TD_CENTER);
            G->text(tdFont14, "Add", MENU_X + 38, ry + 4, C_ACCENT);
        }
    }
    G->clearClip();
    if (n * MENU_RH > MENU_VIEW) {
        int th = MENU_VIEW * MENU_VIEW / (n * MENU_RH);
        int ty = MENU_TOP + S.menuScroll * (MENU_VIEW - th) / (n * MENU_RH - MENU_VIEW);
        G->fillRoundRect(MENU_X + MENU_W - 4, ty, 2, th, 1, C_FAINT);
    }
}

void drawPopup() {
    if (S.pop == POP_COLOR) { drawColorPicker(); return; }
    G->blendRect(0, 0, TD_W, TD_H, C_BLACK, 150);
    if (S.pop == POP_MENU || S.pop == POP_VARS) { drawMenu(); return; }
    G->fillRoundRect(POP_X, POP_Y, POP_W, POP_H, rPop(), C_CARD);
    G->roundRect(POP_X, POP_Y, POP_W, POP_H, rPop(), S.pop == POP_CONFIRM ? C_WARN : C_EDGE);
    const int x = POP_X, y = POP_Y, w = POP_W;
    if (S.pop == POP_MSG) {
        G->text(tdFont12, "NEW MESSAGE", x + 14, y + 10, C_ACCENT);
        G->text(tdFont18, S.popRef, x + 14, y + 24, C_TEXT);
        int st[5], ln[5];
        int lines = wrap(tdFont14, S.popText, w - 28, st, ln, 5);
        for (int l = 0; l < lines; l++) textN(tdFont14, S.popText + st[l], ln[l], x + 14, y + 52 + l * 17, C_TEXT);
        drawPopButtons("Reply", "Close", 0);
    } else if (S.pop == POP_STATION) {
        const TdStation* st = findStation(S.popRef);
        G->text(tdFont12, "STATION", x + 14, y + 10, C_ACCENT);
        G->text(tdFont18, S.popRef, x + 14, y + 24, C_TEXT);
        if (st && st->symCode) drawStationIcon(*st, x + w - 28, y + 30);
        if (st) {
            char t[64];
            SB o(t, sizeof(t)); fmtDist(o, st->distM);
            if (st->bearing >= 0) o.s("  ").s(compass(st->bearing)).c(' ').i(st->bearing, 3).c('\x7f');
            G->text(tdFont14, t, x + 14, y + 52, C_TEXT);
            SB a(t, sizeof(t)); fmtAgoSfx(a, st->heardAtS); a.s("   RSSI ").i(st->rssi).s("  SNR ").i(st->snr);
            G->text(tdFont12, t, x + 14, y + 72, C_DIM);
            int s2[2], l2[2];
            int lines = wrap(tdFont12, st->comment, w - 28, s2, l2, 2);
            for (int l = 0; l < lines; l++) textN(tdFont12, st->comment + s2[l], l2[l], x + 14, y + 90 + l * 15, C_DIM);
        }
        drawPopButtons("Message", "Close", 0);
    } else if (S.pop == POP_SCACT) {
        const TdShortcut& sc = S.m->shortcuts[S.menuSel];
        G->text(tdFont12, "QUICK MESSAGE", x + 14, y + 10, C_ACCENT);
        G->textFit(tdFont18, sc.label, x + 14, y + 24, w - 28, C_TEXT);
        char t[24]; SB o(t, sizeof(t)); o.s("To ").s(sc.to);
        G->text(tdFont12, t, x + 14, y + 50, C_DIM);
        int s2[3], l2[3];
        int lines = wrap(tdFont12, sc.text, w - 28, s2, l2, 3);
        for (int l = 0; l < lines; l++) textN(tdFont12, sc.text + s2[l], l2[l], x + 14, y + 68 + l * 15, C_TEXT);
        drawPopButtons("Edit", "Delete", 2);
    } else {    // POP_CONFIRM
        char t[64];
        if (S.confirmId == CONF_RADIO_ENTER) {
            G->text(tdFont12, "STEP 1 OF 2", x + 14, y + 10, C_WARN);
            G->text(tdFont18, "Change radio settings?", x + 14, y + 24, C_TEXT);
            G->text(tdFont12, "Wrong frequency, SF, CR or bandwidth", x + 14, y + 54, C_DIM);
            G->text(tdFont12, "and other stations won't hear you.", x + 14, y + 69, C_DIM);
            G->text(tdFont12, "Stay inside your licence and band plan.", x + 14, y + 84, C_DIM);
            drawPopButtons("Cancel", "Continue", 2);
        } else if (S.confirmId == CONF_RADIO_APPLY) {
            G->text(tdFont12, "STEP 2 OF 2", x + 14, y + 10, C_WARN);
            G->text(tdFont18, "Are you sure?", x + 14, y + 24, C_TEXT);
            SB a(t, sizeof(t)); a.s("From  "); fmtRadio(a, S.m->radioFreqHz, S.m->radioSf, S.m->radioCr);
            a.s("  "); fmtTrim(a, S.m->radioBwHz, 3, 0); a.s("k");
            G->text(tdFont14, t, x + 14, y + 52, C_DIM);
            SB b(t, sizeof(t)); b.s("To      "); fmtRadio(b, S.rfNewHz, S.rfNewSf, S.rfNewCr);
            b.s("  "); fmtTrim(b, S.rfNewBw, 3, 0); b.s("k");
            G->text(tdFont14, t, x + 14, y + 72, C_WARN);
            G->text(tdFont12, "Saved to your config. You can undo later.", x + 14, y + 96, C_FAINT);
            drawPopButtons("Cancel", "Apply", 2);
        } else if (S.confirmId == CONF_CONV_DELETE) {
            int cnt = 0;
            for (int k = 0; k < TD_MAX_MSGS; k++) if (S.m->msgs[k].used && sEqI(S.m->msgs[k].peer, S.popRef)) cnt++;
            G->text(tdFont12, "DELETE CHAT", x + 14, y + 10, C_WARN);
            SB a(t, sizeof(t)); a.s("Delete chat with ").s(S.popRef).c('?');
            G->text(tdFont18, t, x + 14, y + 24, C_TEXT);
            SB b(t, sizeof(t)); b.i(cnt).s(cnt == 1 ? " message is" : " messages are").s(" removed");
            G->text(tdFont12, t, x + 14, y + 54, C_DIM);
            G->text(tdFont12, "from this tracker. This can't be undone.", x + 14, y + 69, C_DIM);
            drawPopButtons("Cancel", "Delete", 2);
        } else if (S.confirmId == CONF_DIGI) {
            G->text(tdFont12, "DIGIPEATER", x + 14, y + 10, C_WARN);
            G->text(tdFont18, "Turn digipeater on?", x + 14, y + 24, C_TEXT);
            G->text(tdFont12, "Your tracker re-sends packets it hears", x + 14, y + 54, C_DIM);
            G->text(tdFont12, "(WIDE1-1 fill-in, same as upstream).", x + 14, y + 69, C_DIM);
            G->text(tdFont12, "It goes back off when the tracker restarts.", x + 14, y + 90, C_FAINT);
            drawPopButtons("Cancel", "Turn on", 2);
        } else if (S.confirmId == CONF_WEB1) {
            G->text(tdFont12, "STEP 1 OF 2", x + 14, y + 10, C_WARN);
            G->text(tdFont18, "Start web setup?", x + 14, y + 24, C_TEXT);
            G->text(tdFont12, "The tracker restarts into setup mode.", x + 14, y + 54, C_DIM);
            G->text(tdFont12, "LoRa, GPS and beacons stop until", x + 14, y + 69, C_DIM);
            G->text(tdFont12, "setup ends.", x + 14, y + 84, C_DIM);
            drawPopButtons("Cancel", "Continue", 2);
        } else if (S.confirmId == CONF_WEB2) {
            G->text(tdFont12, "STEP 2 OF 2", x + 14, y + 10, C_WARN);
            G->text(tdFont18, "Are you sure?", x + 14, y + 24, C_TEXT);
            G->text(tdFont12, "Join WiFi", x + 14, y + 54, C_DIM);
            G->text(tdFont14, "LoRaTracker-AP", x + 92, y + 52, C_TEXT);
            G->text(tdFont12, "then open", x + 14, y + 72, C_DIM);
            G->text(tdFont14, "192.168.4.1", x + 92, y + 70, C_TEXT);
            G->text(tdFont12, "Ends when you save, or after 2 min idle.", x + 14, y + 94, C_FAINT);
            drawPopButtons("Cancel", "Restart", 2);
        } else {
            int i = S.screen == SCR_FORM ? S.scIdx : S.menuSel;
            G->text(tdFont12, "DELETE", x + 14, y + 10, C_WARN);
            G->text(tdFont18, "Delete quick message?", x + 14, y + 24, C_TEXT);
            if (i >= 0 && i < S.m->nShortcuts) G->textFit(tdFont14, S.m->shortcuts[i].label, x + 14, y + 56, w - 28, C_DIM);
            G->text(tdFont12, "You can add it again any time.", x + 14, y + 80, C_FAINT);
            drawPopButtons("Cancel", "Delete", 2);
        }
    }
}

void drawToast() {
    int w = G->textWidth(tdFont12, S.toast) + 24;
    int x = (TD_W - w) / 2, y = S.screen >= SCR_THREAD ? 146 : 178;   // stay clear of compose boxes / buttons
    if (S.screen == SCR_FORM || S.screen == SCR_PROFILES) y = 180;
    G->fillRoundRect(x, y, w, 24, 12, C_TEXT);
    G->text(tdFont12, S.toast, TD_W / 2, y + 4, C_BG, TD_CENTER);
}

void drawLocking() {
    G->blendRect(0, 0, TD_W, TD_H, C_BLACK, 140);
    const int x = 60, y = 66, w = 200, h = 96;
    G->fillRoundRect(x, y, w, h, rPop(), C_CARD);
    G->roundRect(x, y, w, h, rPop(), C_EDGE);
    drawPadlock(x + 18, y + 16, C_ACCENT, C_CARD);
    G->text(tdFont18, "Locking...", x + 40, y + 12, C_TEXT);
    int pct = (int)((nowMs() - S.lockingAt) * 100 / LOCKING_MS);
    progressBar(x + 18, y + 48, w - 36, 6, pct);
    G->text(tdFont12, "Tap or press any key to cancel", x + w / 2, y + 66, C_DIM, TD_CENTER);
}

void drawBoot() {
    drawLogo(160, 62);
    G->text(tdFont28, "LoRa APRS", 160, 98, C_TEXT, TD_CENTER);
    G->text(tdFont12, "TRACKER  -  T-DECK PLUS", 160, 134, C_DIM, TD_CENTER);
    progressBar(70, 162, 180, 5, S.bootPct);
    {   // up to two lines, e.g. upstream's WiFi setup screen: network name and address
        char l1[80]; int k = 0;
        for (; S.bootText[k] && S.bootText[k] != '\n' && k < 79; k++) l1[k] = S.bootText[k];
        l1[k] = 0;
        G->text(tdFont12, l1, 160, 170, C_FAINT, TD_CENTER);
        if (S.bootText[k] == '\n') G->text(tdFont12, S.bootText + k + 1, 160, 185, C_DIM, TD_CENTER);
    }
    char t[48]; SB o(t, sizeof(t));
    o.s(S.m->callsign).s("   ");
    o.s(radioRegion(S.m->radioFreqHz, S.m->radioSf, S.m->radioCr)).c(' ');
    fmtTrim(o, S.m->radioFreqHz, 6, 3);
    G->text(tdFont12, t, 160, 202, C_DIM, TD_CENTER);
    {   // credits: the upstream firmware author, then this UI
        const char* a = "Firmware by CA2RXU";
        const char* b = "UI by M7USD";
        int wa = G->textWidth(tdFont12, a), wb = G->textWidth(tdFont12, b);
        int x = 160 - (wa + wb + 18) / 2;
        x = G->text(tdFont12, a, x, 220, C_FAINT);
        G->fillCircle(x + 9, 228, 2, C_ACCENT);
        G->text(tdFont12, b, x + 18, 220, C_FAINT);
    }
}

// ------------------------------------------------------------------ lock screen widgets
const int LW_X = 10, LW_Y = 92, LW_W = 300, LW_H = 78;
const int LW_TX = LW_X + 84;    // text column right of the round gauge

void lockWidgetLocator() {
    const TdModel& m = *S.m;
    int cx = LW_X + 40, cy = LW_Y + LW_H / 2;
    // globe
    G->circle(cx, cy, 25, C_ACCENT);
    G->circle(cx, cy, 24, C_ACCENT);
    G->vLine(cx, cy - 24, 49, C_ACC_DK);
    G->hLine(cx - 24, cy, 49, C_ACC_DK);
    G->hLine(cx - 20, cy - 12, 41, C_ACC_DK);
    G->hLine(cx - 20, cy + 12, 41, C_ACC_DK);
    for (int k = -1; k <= 1; k += 2) {
        G->line(cx + k * 9, cy - 22, cx + k * 14, cy, C_ACC_DK);
        G->line(cx + k * 14, cy, cx + k * 9, cy + 22, C_ACC_DK);
    }
    if (m.gpsFix) { G->fillCircle(cx + 7, cy - 6, 5, C_BG); G->fillCircle(cx + 7, cy - 6, 3, C_OK); }
    char t[40];
    G->text(tdFont12, "MAIDENHEAD LOCATOR", LW_TX, LW_Y + 8, C_DIM);
    if (m.gpsFix) { SB o(t, sizeof(t)); fmtLocator(o, m.lat, m.lon); }
    else sCopy(t, "------", sizeof(t));
    G->text(tdFont28, t, LW_TX, LW_Y + 20, m.gpsFix ? C_TEXT : C_FAINT);
    int bars = m.sats >= 10 ? 5 : m.sats / 2;
    for (int k = 0; k < 5; k++) {
        int bh = 3 + k * 2;
        G->fillRect(LW_TX + k * 4, LW_Y + 71 - bh, 3, bh, k < bars ? (m.gpsFix ? C_OK : C_WARN) : C_LINE);
    }
    SB o(t, sizeof(t)); o.i(m.sats).s(m.sats == 1 ? " satellite" : " satellites").s(m.gpsFix ? " - fix" : " - searching");
    G->text(tdFont12, t, LW_TX + 24, LW_Y + 59, C_DIM);
}

void lockWidgetNextTx() {
    const TdModel& m = *S.m;
    int cx = LW_X + 40, cy = LW_Y + LW_H / 2;
    int total = m.beaconIntervalS > 0 ? m.beaconIntervalS : 120;
    int left = m.nextBeaconS;
    int lit = 0;
    if (left >= 0) { lit = (total - (left > total ? total : left)) * 24 / total; }
    dotRing(cx, cy, 25, 24, lit, C_ACCENT, C_LINE);
    G->text(tdFont14, "TX", cx, cy - 9, left >= 0 ? C_ACCENT : C_FAINT, TD_CENTER);
    char t[48];
    G->text(tdFont12, "NEXT BEACON IN", LW_TX, LW_Y + 8, C_DIM);
    if (left >= 0) { SB o(t, sizeof(t)); o.i(left / 60).c(':').i(left % 60, 2); }
    else sCopy(t, "--:--", sizeof(t));
    G->text(tdFont28, t, LW_TX, LW_Y + 20, left >= 0 ? C_TEXT : C_FAINT);
    SB o(t, sizeof(t));
    if (left < 0) o.s("Waiting for a GPS fix");
    else {
        o.s(m.smartBeacon ? "smart beacon" : "fixed rate").s(" - ");
        if (m.lastBeaconS) { o.s("last "); fmtAgoSfx(o, m.lastBeaconS); } else o.s("no beacon yet");
    }
    G->text(tdFont12, t, LW_TX, LW_Y + 59, C_DIM);
}

void lockWidgetMotion() {
    const TdModel& m = *S.m;
    const bool imp = m.settings.imperial, ft = m.settings.altFeet;
    int cx = LW_X + 40, cy = LW_Y + LW_H / 2;
    drawCompassRing(cx, cy, 26);
    bool moving = m.gpsFix && m.speedKmh >= 1.0f;
    if (moving) drawArrow(cx, cy, 18, m.courseDeg, C_ACCENT);
    else G->fillCircle(cx, cy, 3, C_FAINT);
    char t[40];
    G->text(tdFont12, "SPEED & HEADING", LW_TX, LW_Y + 8, C_DIM);
    float sp = imp ? m.speedKmh * 0.621371f : m.speedKmh;
    SB o(t, sizeof(t)); o.i((long)(sp + 0.5f));
    int x = G->text(tdFont28, t, LW_TX, LW_Y + 20, m.gpsFix ? C_TEXT : C_FAINT);
    G->text(tdFont14, imp ? "mph" : "km/h", x + 5, LW_Y + 34, C_DIM);
    SB h(t, sizeof(t));
    if (moving) h.s(compass((int)m.courseDeg)).c(' ').i((long)m.courseDeg, 3).c('\x7f'); else h.s("--");
    G->text(tdFont18, t, LW_X + LW_W - 12, LW_Y + 26, moving ? C_ACCENT : C_FAINT, TD_RIGHT);
    SB a(t, sizeof(t)); a.s("Altitude ").i((long)(ft ? m.altM * 3.28084f : m.altM)).s(ft ? " ft" : " m");
    G->text(tdFont12, t, LW_TX, LW_Y + 59, C_DIM);
}

void lockWidgetStation() {
    const TdStation* st = lastHeard();
    int cx = LW_X + 40, cy = LW_Y + LW_H / 2;
    drawCompassRing(cx, cy, 26);
    G->text(tdFont12, "LAST HEARD", LW_TX, LW_Y + 8, C_DIM);
    if (!st) {
        G->fillCircle(cx, cy, 3, C_FAINT);
        G->text(tdFont18, "Nobody yet", LW_TX, LW_Y + 26, C_FAINT);
        return;
    }
    if (st->bearing >= 0) drawArrow(cx, cy, 18, st->bearing, C_ACCENT);
    else G->fillCircle(cx, cy, 3, C_FAINT);
    G->textFit(tdFont18, st->call, LW_TX, LW_Y + 24, 120, C_TEXT);
    char t[48];
    SB o(t, sizeof(t)); fmtDist(o, st->distM);
    G->text(tdFont18, t, LW_X + LW_W - 12, LW_Y + 24, C_ACCENT, TD_RIGHT);
    SB a(t, sizeof(t));
    if (st->bearing >= 0) a.s(compass(st->bearing)).c(' ').i(st->bearing, 3).c('\x7f').s("  ");
    fmtAgoSfx(a, st->heardAtS); a.s("  RSSI ").i(st->rssi);
    G->text(tdFont12, t, LW_TX, LW_Y + 59, C_DIM);
}

void lockStat(int x, int y, const char* label, const char* value) {
    G->text(tdFont12, label, x, y, C_DIM);
    G->text(tdFont18, value, x, y + 13, C_TEXT);
}

void lockWidgetStats() {
    const TdModel& m = *S.m;
    char t[24];
    { SB o(t, sizeof(t)); o.i(m.rxCount); lockStat(LW_X + 14, LW_Y + 4, "RX", t); }
    { SB o(t, sizeof(t)); o.i(m.txCount); lockStat(LW_X + 84, LW_Y + 4, "TX", t); }
    {
        uint32_t up = nowS();
        SB o(t, sizeof(t));
        if (up >= 3600) o.i((long)(up / 3600)).s("h ").i((long)(up / 60 % 60)).c('m'); else o.i((long)(up / 60)).c('m');
        lockStat(LW_X + 154, LW_Y + 4, "UPTIME", t);
    }
    { SB o(t, sizeof(t)); o.f(m.battV, 2).c('V'); lockStat(LW_X + 230, LW_Y + 4, "BATTERY", t); }
    { int idx[TD_MAX_STATIONS]; SB o(t, sizeof(t)); o.i(stationOrder(idx)); lockStat(LW_X + 14, LW_Y + 40, "HEARD", t); }
    { SB o(t, sizeof(t)); o.i(m.sats); lockStat(LW_X + 84, LW_Y + 40, "SATS", t); }
    { SB o(t, sizeof(t)); o.s(radioRegion(m.radioFreqHz, m.radioSf, m.radioCr)).s(" SF").i(m.radioSf); lockStat(LW_X + 154, LW_Y + 40, "RADIO", t); }
}

void drawLockScreen() {
    drawStatusIcons(TD_W - 6, 2);
    G->text(tdFont12, S.m->callsign, 10, 4, C_DIM);

    LocalTime t = localTime();
    char buf[48];
    if (t.valid) {
        SB o(buf, sizeof(buf)); o.i(t.h, 2).c(':').i(t.mi, 2);
        G->text(tdFont48, buf, 160, 0, C_TEXT, TD_CENTER);
        char d2[32]; SB d(d2, sizeof(d2)); d.c(' ').i(t.d).s(ordinal(t.d)).c(' ').s(MONTHS[t.mo - 1]);
        int w1 = G->textWidth(tdFont18, DAY_LONG[t.wd]), w2 = G->textWidth(tdFont18, d2);
        int x = G->text(tdFont18, DAY_LONG[t.wd], 160 - (w1 + w2) / 2, 64, C_ACCENT);
        G->text(tdFont18, d2, x, 64, C_DIM);
    } else {
        G->text(tdFont48, "--:--", 160, 0, C_FAINT, TD_CENTER);
        G->text(tdFont14, "Waiting for GPS time", 160, 66, C_DIM, TD_CENTER);
    }

    // widget card: double tap it, or roll left / right, to change view
    G->fillRoundRect(LW_X, LW_Y, LW_W, LW_H, rPop(), C_CARD);
    G->roundRect(LW_X, LW_Y, LW_W, LW_H, rPop(), C_EDGE);
    uint8_t v = S.m->settings.lockView % LV_COUNT;
    switch (v) {
        case LV_LOCATOR: lockWidgetLocator(); break;
        case LV_NEXT_TX: lockWidgetNextTx(); break;
        case LV_MOTION:  lockWidgetMotion(); break;
        case LV_STATION: lockWidgetStation(); break;
        default:         lockWidgetStats(); break;
    }
    for (int k = 0; k < LV_COUNT; k++) {
        int dx = 160 + (k * 2 - (LV_COUNT - 1)) * 6;
        G->fillCircle(dx, LW_Y + LW_H + 7, 2, k == v ? C_ACCENT : C_LINE);
    }

    int um = unreadMsgs();
    const TdMessage* last = latestUnread();
    if (um && last) {
        G->fillRoundRect(LW_X, 184, LW_W, 24, 10, C_ACC_DK);
        drawEnvelope(LW_X + 10, 191, C_ON_ACC);
        char pv[96]; SB p(pv, sizeof(pv));
        if (!S.m->settings.lockMsg) p.i(um).s(um == 1 ? " new message" : " new messages");
        else { if (um > 1) p.i(um).s(" new - "); p.s(last->peer).s(": ").s(last->text); }
        G->textFit(tdFont12, pv, LW_X + 30, 188, LW_W - 40, C_ON_ACC);
    }

    if (S.btnDown && !S.btnSwallow) {
        int pct = (int)((nowMs() - S.btnAt) * 100 / UNLOCK_HOLD_MS);
        G->text(tdFont12, "Keep holding...", 160, 212, C_ACCENT, TD_CENTER);
        progressBar(80, 230, 160, 5, pct);
    } else {
        const char* hint = "Hold trackball to unlock";
        int w = G->textWidth(tdFont12, hint) + 18;
        int x = 160 - w / 2;
        drawPadlock(x, 215, C_FAINT, bgAt(225));
        G->text(tdFont12, hint, x + 18, 216, C_FAINT);
    }
}

// ------------------------------------------------------------------ input routing
bool hasLongAction() {
    if (S.pop == POP_MENU) return S.menuSel < S.m->nShortcuts;
    if (S.pop) return false;
    int idx[TD_MAX_STATIONS];
    return (S.screen == SCR_HOME && S.sel[SCR_HOME] == 1) || S.screen == SCR_MSGS || S.screen == SCR_NEWMSG
        || (S.screen == SCR_NEAR && S.sel[SCR_NEAR] < stationOrder(idx));
}

void longAction() {
    if (S.pop == POP_MENU) openShortcutActions(S.menuSel);
    else if (!S.pop && S.screen == SCR_MSGS && S.sel[SCR_MSGS] > 0) {   // hold a conversation: delete it
        int idx[TD_MAX_MSGS];
        int n = conversations(idx, TD_MAX_MSGS);
        int r = S.sel[SCR_MSGS] - 1;
        if (r < n) { sCopy(S.popRef, S.m->msgs[idx[r]].peer, sizeof(S.popRef)); confirm(CONF_CONV_DELETE); }
    }
    else if (!S.pop && S.screen == SCR_NEAR) {          // hold a station: Friend Finder
        int idx[TD_MAX_STATIONS];
        int n = stationOrder(idx);
        if (S.sel[SCR_NEAR] < n) openFinder(S.m->stations[idx[S.sel[SCR_NEAR]]].call);
    }
    else openShortcutMenu();
}

void handleClick() {
    if (S.pop) { popupActivate(S.popSel); return; }
    switch (S.screen) {
        case SCR_THREAD: sendCompose(); break;
        case SCR_NEWMSG: {
            if (S.newSel >= 0) {
                int idx[TD_MAX_STATIONS];
                int n = stationOrder(idx);
                if (S.newSel < n) openThread(S.m->stations[idx[S.newSel]].call);
            } else if (S.toBuf[0]) openThread(S.toBuf);
            break;
        }
        case SCR_FORM: fieldActivate(); break;
        case SCR_FIND: if (findStation(S.ffCall)) showStationPopup(S.ffCall); break;
        case SCR_PROFILES: if (S.profSel < S.m->nProfiles) openProfileForm(S.profSel); break;
        default:
            if (S.screen <= SCR_SETUP) activateList(S.screen);
            break;
    }
}

void menuMove(int d) {
    int s = S.menuSel + d;
    if (s < 0 || s >= menuCount()) return;
    S.menuSel = s;
    menuEnsureVisible();
    S.dirty = true;
}

void handleDir(uint8_t dir) {
    if (S.pop == POP_COLOR) { colorDir(dir); return; }
    if (S.pop == POP_MENU || S.pop == POP_VARS) {
        if (dir == TDB_UP) menuMove(-1);
        else if (dir == TDB_DOWN) menuMove(1);
        return;
    }
    if (S.pop) {
        if (dir == TDB_LEFT) S.popSel = 0;
        else if (dir == TDB_RIGHT) S.popSel = 1;
        S.popUntil = 0;
        S.dirty = true;
        return;
    }
    switch (S.screen) {
        case SCR_THREAD:
            if (dir == TDB_UP) S.threadScroll += 24;
            else if (dir == TDB_DOWN) { S.threadScroll -= 24; if (S.threadScroll < 0) S.threadScroll = 0; }
            S.dirty = true;
            return;
        case SCR_NEWMSG: {
            int idx[TD_MAX_STATIONS];
            int n = stationOrder(idx);
            if (dir == TDB_DOWN && S.newSel + 1 < n) S.newSel++;
            else if (dir == TDB_UP && S.newSel >= 0) S.newSel--;
            S.dirty = true;
            return;
        }
        case SCR_FIND:
            if (dir == TDB_UP) ffZoom(1, false);
            else if (dir == TDB_DOWN) ffZoom(-1, false);
            return;
        case SCR_PROFILES:
            if (dir == TDB_UP && S.profSel > 0) S.profSel--;
            else if (dir == TDB_DOWN && S.profSel + 1 < S.m->nProfiles) S.profSel++;
            S.dirty = true;
            return;
        case SCR_FORM: {
            Field& f = S.f[S.fFocus];
            bool cyc = f.type == F_BOOL || f.type == F_ENUM || f.type == F_SLIDER || (f.type == F_CHAR && f.cycle);
            if (dir == TDB_UP) formMove(-1);
            else if (dir == TDB_DOWN) formMove(1);
            else if (cyc) fieldCycle(f, dir == TDB_LEFT ? -1 : 1);

            S.dirty = true;
            return;
        }
        default: break;
    }
    int scr = S.screen;
    if (scr == SCR_SETUP && S.editing) {
        const Row& row = ROWS[S.sel[SCR_SETUP]];
        if (dir == TDB_LEFT || dir == TDB_DOWN) adjustSlider(row.id, -1);
        else if (dir == TDB_RIGHT || dir == TDB_UP) adjustSlider(row.id, 1);
        return;
    }
    // Left / right never change tab: tabs are touch, or the H M N A S keys (see key()).
    if (dir == TDB_LEFT || dir == TDB_RIGHT) return;
    if (scr == SCR_HOME) {
        if (dir == TDB_UP || dir == TDB_DOWN) { S.sel[SCR_HOME] ^= 1; S.dirty = true; }
        return;
    }
    moveSel(scr, dir == TDB_UP ? -1 : 1);
}

void tapList(int scr, int y) {
    if (y < LIST_Y || y >= LIST_B) return;
    int yy = y - LIST_Y + S.scroll[scr];
    int r = -1;
    if (scr == SCR_SETUP) {
        int acc = 0;
        for (int k = 0; k < N_ROWS; k++) {
            int h = ROWS[k].type == R_HDR ? HDR_H : ROW_H;
            if (yy >= acc && yy < acc + h) { r = k; break; }
            acc += h;
        }
        if (r < 0 || ROWS[r].type == R_HDR) return;
    } else {
        r = yy / listRowH(scr);
        if (r >= listCount(scr)) return;
    }
    S.sel[scr] = r;
    S.dirty = true;
    activateList(scr);
}

void tapSetup(int x, int y) {
    int yy = y - LIST_Y + S.scroll[SCR_SETUP];
    int acc = 0;
    for (int k = 0; k < N_ROWS; k++) {
        int h = ROWS[k].type == R_HDR ? HDR_H : ROW_H;
        if (yy >= acc && yy < acc + h) {
            if (ROWS[k].type == R_SLIDER && x >= 158 && x <= 274) {
                int v, lo, hi, st;
                sliderInfo(ROWS[k].id, v, lo, hi, st);
                S.sel[SCR_SETUP] = k;
                setSlider(ROWS[k].id, lo + (x - 168) * (hi - lo) / 96);
            } else {
                tapList(SCR_SETUP, y);
            }
            return;
        }
        acc += h;
    }
}

void tapForm(int x, int y) {
    if (y < LIST_Y || y >= LIST_B) return;
    int yy = y - LIST_Y + S.fScroll, acc = 0;
    for (int i = 0; i < S.nf; i++) {
        int h = fieldH(S.f[i]);
        if (yy >= acc && yy < acc + h) {
            Field& f = S.f[i];
            if (f.type == F_INFO || f.type == F_PREVIEW) return;
            formFocus(i);
            if (f.type == F_BOOL || f.type == F_BUTTON) fieldActivate();
            else if (f.type == F_ENUM) fieldCycle(f, x < 217 ? -1 : 1);
            else if (f.type == F_COLOR) openColor(f);
            else if (f.type == F_SLIDER && x >= 124) {
                int v = f.lo + ((x - 132) * (f.hi - f.lo) + 68) / 136;
                if (v < f.lo) v = f.lo;
                if (v > f.hi) v = f.hi;
                *f.e = (uint8_t)v;
                if (S.formKind == FORM_THEME) themeEdited(&f);
            }
            else if (f.type == F_CHAR && f.cycle && x >= 124) fieldCycle(f, 1);
            return;
        }
        acc += h;
    }
}

int menuRowAt(int y) {
    if (y < MENU_TOP || y >= MENU_TOP + MENU_VIEW) return -1;
    int i = (y - MENU_TOP + S.menuScroll) / MENU_RH;
    return i < menuCount() ? i : -1;
}

bool popupButtonHit(int x, int y, int& b) {
    if (y >= POP_Y + POP_H - 40 && y <= POP_Y + POP_H - 10) {
        if (x >= POP_X + 14 && x <= POP_X + 134) { b = 0; return true; }
        if (x >= POP_X + POP_W - 134 && x <= POP_X + POP_W - 14) { b = 1; return true; }
    }
    return false;
}

void tap(int x, int y) {
    if (S.pop == POP_COLOR) { colorTap(x, y); return; }
    if (S.pop == POP_MENU || S.pop == POP_VARS) {
        if (x < MENU_X || x > MENU_X + MENU_W || y < MENU_Y || y > MENU_Y + MENU_H) { S.pop = POP_NONE; S.dirty = true; return; }
        int i = menuRowAt(y);
        if (i >= 0) { S.menuSel = i; menuActivate(i); }
        return;
    }
    if (S.pop) {
        int b;
        if (popupButtonHit(x, y, b)) { popupActivate(b); return; }
        if (x < POP_X || x > POP_X + POP_W || y < POP_Y || y > POP_Y + POP_H) back();
        return;
    }
    if (y < STATUS_H + 2) { gotoTab(SCR_ALERTS); return; }
    if (y >= TABBAR_Y) { gotoTab(x / 64); return; }
    bool headerBack = y < LIST_Y && x < 60;
    switch (S.screen) {
        case SCR_HOME:
            if (y >= 172 && y <= 202) {
                if (x >= 150 && x < 228) { S.sel[SCR_HOME] = 0; sendBeacon(); }
                else if (x >= 234) { S.sel[SCR_HOME] = 1; openNewMsg(); }
            } else if (y >= 114 && y < 166) {
                const TdStation* st = lastHeard();
                if (st) showStationPopup(st->call);
            }
            break;
        case SCR_THREAD:
            if (headerBack) back();
            else if (y >= 176 && x >= 250) sendCompose();
            break;
        case SCR_NEWMSG:
            if (headerBack) back();
            else if (y < LIST_Y && x > 220) openShortcutMenu();
            else if (y >= 50 && y < 80) S.newSel = -1;
            else if (y >= 104 && y < LIST_B) {
                int idx[TD_MAX_STATIONS];
                int n = stationOrder(idx);
                int r = (y - 104) / 26;
                if (r < n) openThread(S.m->stations[idx[r]].call);
            }
            break;
        case SCR_PROFILES:
            if (headerBack) back();
            else if (y >= LIST_Y) {
                int r = (y - LIST_Y) / 44;
                if (r < S.m->nProfiles) { S.profSel = r; openProfileForm(r); }
            }
            break;
        case SCR_ALERTS:
            if (y < LIST_Y && y >= CONTENT_Y && x > 220) { if (notifCount()) { clearAlerts(); toast("Alerts cleared"); } }
            else tapList(SCR_ALERTS, y);
            break;
        case SCR_FIND:
            if (headerBack) back();
            else if (y >= LIST_Y) ffZoom(1, true);            // any tap: next range, round again after 50 m
            break;
        case SCR_FORM:
            if (headerBack) { leaveForm(); toast("Not saved"); }
            else tapForm(x, y);
            break;
        case SCR_SETUP:
            tapSetup(x, y);
            break;
        default:
            tapList(S.screen, y);
            break;
    }
    S.dirty = true;
}

bool touchLongTarget(int x, int y) {
    if (S.pop == POP_MENU) {
        int i = menuRowAt(y);
        if (i >= 0 && i < S.m->nShortcuts && x >= MENU_X && x <= MENU_X + MENU_W) { S.menuSel = i; return true; }
        return false;
    }
    if (S.pop) return false;
    if (S.screen == SCR_HOME) return y >= 172 && y <= 202 && x >= 234;
    if (S.screen == SCR_MSGS && y >= LIST_Y && y < LIST_B) {
        int r = (y - LIST_Y + S.scroll[SCR_MSGS]) / 38;           // row 0 = New message, then conversations
        int idx[TD_MAX_MSGS];
        if (r == 0 || r - 1 < conversations(idx, TD_MAX_MSGS)) { S.sel[SCR_MSGS] = r; S.dirty = true; return true; }
        return false;
    }
    if (S.screen == SCR_NEAR && y >= LIST_Y && y < LIST_B) {
        int idx[TD_MAX_STATIONS];
        int r = (y - LIST_Y + S.scroll[SCR_NEAR]) / listRowH(SCR_NEAR);
        if (r < stationOrder(idx)) { S.sel[SCR_NEAR] = r; S.dirty = true; return true; }
    }
    return false;
}

// Common start of every input. Returns true when the input must be swallowed.
bool inputGate() {
    S.lastKbActivity = nowMs();
    if (S.booting) return true;
    if (S.lockingAt) { S.lockingAt = 0; toast("Lock cancelled"); return true; }
    if (S.locked) { lockedWake(10000); return true; }
    if (!S.screenOn) { wake(); return true; }
    S.lastInput = nowMs();
    return false;
}

bool inLockWidget(int x, int y) { return x >= LW_X && x <= LW_X + LW_W && y >= LW_Y && y <= LW_Y + LW_H + 12; }

} // namespace

// ====================================================================== public API
namespace TDUI {

void loadDefaultShortcuts(TdModel* m) {
    m->nShortcuts = 0;
    for (unsigned k = 0; k < sizeof(DEFAULT_SHORTCUTS) / sizeof(DEFAULT_SHORTCUTS[0]) && m->nShortcuts < TD_MAX_SHORTCUTS; k++) {
        TdShortcut& s = m->shortcuts[m->nShortcuts++];
        sCopy(s.label, DEFAULT_SHORTCUTS[k].label, sizeof(s.label));
        sCopy(s.to, DEFAULT_SHORTCUTS[k].to, sizeof(s.to));
        sCopy(s.text, DEFAULT_SHORTCUTS[k].text, sizeof(s.text));
    }
}

void begin(TdModel* model, const TdHost* host) {
    S = State();
    S.m = model;
    S.h = host;
    if (S.m->settings.kbLight != 1) S.m->settings.kbLight = 2;
    applyTheme(S.m);
    S.screen = SCR_HOME;
    S.tab = SCR_HOME;
    S.newSel = -1;
    S.sel[SCR_SETUP] = 1;
    S.screenOn = false;
    S.booting = true;
    sCopy(S.bootText, "Starting...", sizeof(S.bootText));
    S.begun = true;
    wake();
    S.dirty = true;
}

TdModel& model() { return *S.m; }

void markDirty() {
    if (S.m) {
        if (S.m->settings.kbLight != 1) S.m->settings.kbLight = 2;
        reapplyTheme();
        if (S.m->settings.profile < S.m->nProfiles) sCopy(S.m->callsign, S.m->profiles[S.m->settings.profile].callsign, sizeof(S.m->callsign));
    }
    S.dirty = true;
}

bool screenOn() { return S.screenOn; }
bool locked() { return S.locked; }

void bootStatus(const char* text, uint8_t percent) {
    sCopy(S.bootText, text, sizeof(S.bootText));
    S.bootPct = percent;
    S.dirty = true;
}

void bootDone() {
    S.booting = false;
    S.lastInput = nowMs();
    S.dirty = true;
}

void key(uint8_t ch) {
    if (!S.begun || inputGate()) return;
    S.dirty = true;
    if (S.pop == POP_COLOR) { colorKey(ch); return; }
    if (S.pop == POP_MENU || S.pop == POP_VARS) {
        if (ch == TDK_ESC || ch == TDK_BACKSPACE) back();
        else if (ch == TDK_ENTER) menuActivate(S.menuSel);
        else if ((ch == 'e' || ch == 'E') && S.pop == POP_MENU && S.menuSel < S.m->nShortcuts) openShortcutActions(S.menuSel);
        return;
    }
    if (S.pop) {
        if (ch == TDK_ESC || ch == TDK_BACKSPACE) back();
        else if (ch == TDK_ENTER) popupActivate(S.popSel);
        else if ((ch == 'r' || ch == 'R') && S.pop == POP_MSG) popupActivate(0);
        return;
    }
    if (S.screen == SCR_FORM) { formKey(ch); return; }
    if (S.screen == SCR_THREAD) {
        int n = sLen(S.compose);
        if (ch == TDK_ENTER) sendCompose();
        else if (ch == TDK_ESC) back();
        else if (ch == TDK_BACKSPACE) { if (n) S.compose[n - 1] = 0; else back(); }
        else if (ch >= 32 && ch < 127 && n < TD_MSG_LEN && ch != '|' && ch != '~' && ch != '{') { S.compose[n] = (char)ch; S.compose[n + 1] = 0; }
        return;
    }
    if (S.screen == SCR_NEWMSG) {
        int n = sLen(S.toBuf);
        char c = sUp((char)ch);
        if (ch == TDK_ENTER) handleClick();
        else if (ch == TDK_ESC) back();
        else if (ch == TDK_BACKSPACE) { if (n) S.toBuf[n - 1] = 0; else back(); }
        else if (((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-') && n < 9) { S.toBuf[n] = c; S.toBuf[n + 1] = 0; S.newSel = -1; }
        return;
    }
    if (ch == TDK_ENTER) { handleClick(); return; }
    if (ch == TDK_ESC || ch == TDK_BACKSPACE) { back(); return; }
    char c = sUp((char)ch);
    if (c == ' ' && S.screen == SCR_HOME) { startLocking(); return; }
    if (S.screen <= SCR_SETUP && !S.editing) {          // main tabs: letter keys jump straight to a tab
        int t = c == 'H' ? SCR_HOME : c == 'M' ? SCR_MSGS : c == 'N' ? SCR_NEAR : c == 'A' ? SCR_ALERTS : c == 'S' ? SCR_SETUP : -1;
        if (t >= 0) { gotoTab(t); return; }
    }
    if (c == 'W' && (S.screen == SCR_MSGS || S.screen == SCR_HOME)) { openNewMsg(); return; }
    if (c == 'Q' && (S.screen == SCR_MSGS || S.screen == SCR_HOME)) { openShortcutMenu(); return; }
    if (c == 'B' && S.screen == SCR_HOME) { sendBeacon(); return; }
    if (c == 'C' && S.screen == SCR_ALERTS) { if (notifCount()) { clearAlerts(); toast("Alerts cleared"); } return; }
    if (c == ' ' && (S.screen == SCR_SETUP || S.screen == SCR_PROFILES)) { handleClick(); return; }
}

void trackball(uint8_t dir) {
    if (!S.begun) return;
    if (S.locked && !S.booting) {
        bool was = S.screenOn;
        S.lastKbActivity = nowMs();
        lockedWake(10000);
        if (was && (dir == TDB_LEFT || dir == TDB_RIGHT)) cycleLockView(dir == TDB_RIGHT ? 1 : -1);
        return;
    }
    if (inputGate()) return;
    S.dirty = true;
    handleDir(dir);
}

void trackballButton(bool down) {
    if (!S.begun) return;
    uint32_t n = nowMs();
    if (down) {
        if (S.btnDown) return;
        S.btnDown = true;
        S.btnAt = n;
        S.btnLong = false;
        S.btnSwallow = false;
        if (S.locked) { lockedWake(10000); return; }      // the hold itself unlocks (see tick)
        S.btnSwallow = inputGate();
        return;
    }
    if (!S.btnDown) return;
    S.btnDown = false;
    S.dirty = true;
    if (S.btnSwallow || S.btnLong || S.locked) return;
    handleClick();
}

void touch(uint8_t state, int x, int y) {
    if (!S.begun) return;
    if (S.locked && !S.booting) {
        if (state == TDT_DOWN) {
            S.lockTouchWasOn = S.screenOn;
            S.touching = true;
            lockedWake(10000);
        } else if (state == TDT_UP && S.touching) {
            S.touching = false;
            uint32_t n = nowMs();
            if (S.lockTouchWasOn && inLockWidget(x, y)) {
                if (S.lastTapAt && n - S.lastTapAt < DOUBLE_TAP_MS) { cycleLockView(1); S.lastTapAt = 0; }
                else S.lastTapAt = n;
            }
        }
        return;
    }
    if (state == TDT_DOWN) {
        S.swallowTouch = inputGate();
        S.touching = true;
        S.dragged = false;
        S.touchLong = false;
        S.touchAt = nowMs();
        S.tx0 = x; S.ty0 = y; S.tyLast = y;
        if (!S.swallowTouch && S.pop == POP_COLOR) colorSlide(x, y);
        return;
    }
    if (!S.touching) return;
    S.lastInput = nowMs();
    if (state == TDT_MOVE) {
        if (S.swallowTouch || S.touchLong) return;
        if (S.pop == POP_COLOR) { colorSlide(x, y); return; }
        int dy = y - S.tyLast;
        if (!S.dragged && (y - S.ty0 > 6 || S.ty0 - y > 6)) S.dragged = true;
        if (S.dragged && dy) {
            if (S.pop == POP_MENU || S.pop == POP_VARS) {
                S.menuScroll -= dy;
                int maxS = menuCount() * MENU_RH - MENU_VIEW;
                if (S.menuScroll > maxS) S.menuScroll = maxS;
                if (S.menuScroll < 0) S.menuScroll = 0;
            } else if (S.screen == SCR_FORM) {
                S.fScroll -= dy;
                int maxS = formTotalH() - (LIST_B - LIST_Y);
                if (S.fScroll > maxS) S.fScroll = maxS;
                if (S.fScroll < 0) S.fScroll = 0;
            } else if (S.screen == SCR_THREAD) { S.threadScroll += dy; if (S.threadScroll < 0) S.threadScroll = 0; }
            else if (S.screen >= SCR_MSGS && S.screen <= SCR_SETUP) { S.scroll[S.screen] -= dy; clampScroll(S.screen); }
            S.tyLast = y;
            S.dirty = true;
        }
        return;
    }
    S.touching = false;
    if (S.swallowTouch) { S.swallowTouch = false; return; }
    if (S.touchLong) return;
    if (!S.dragged) tap(x, y);
}

void onMessage(const char* from, const char* text) {
    if (!S.begun) return;
    {   // a message with no text (a service that had nothing to send back) still shows as something
        const char* q = text; while (*q == ' ' || *q == '\r' || *q == '\n') q++;
        if (!*q) text = "(empty message)";
    }
    addMsg(from, text, false);
    bool viewing = S.screen == SCR_THREAD && sEqI(S.peer, from) && S.screenOn && !S.locked;
    char title[24]; SB t(title, sizeof(title)); t.s("Message from ").s(from);
    addNotif(TDN_MESSAGE, title, text, from);
    if (viewing) {
        for (int k = 0; k < TD_MAX_MSGS; k++) if (S.m->msgs[k].used && sEqI(S.m->msgs[k].peer, from)) S.m->msgs[k].unread = false;
        for (int k = 0; k < TD_MAX_NOTIF; k++)
            if (S.m->notifs[k].used && S.m->notifs[k].kind == TDN_MESSAGE && sEqI(S.m->notifs[k].ref, from) && S.m->notifs[k].atS >= nowS()) S.m->notifs[k].used = false;  // the one just added
    } else if (!S.locked && !S.booting && S.m->settings.msgPopup && S.screenOn
               && (S.screen == SCR_HOME || S.screen == SCR_MSGS || S.screen == SCR_NEAR || S.screen == SCR_ALERTS)
               && (S.pop == POP_NONE || S.pop == POP_MSG)) {
        // One message window at a time: a newer message replaces it. Setup, chats, forms and other
        // windows are never covered: the Alerts badge and the status bar envelope show it instead.
        sCopy(S.popRef, from, sizeof(S.popRef));
        sCopy(S.popText, text, sizeof(S.popText));
        S.pop = POP_MSG;
        S.popSel = 0;
        S.popUntil = nowMs() + 12000;
    }
    if (S.m->settings.soundMsg) playSound(SE_MSG);
    kbFlash();
    if (S.locked) { if (S.m->settings.lockMsg) lockedWake(10000); }    // shows briefly, then the screen goes off again
    else if (S.screenOn) S.lastInput = nowMs();                         // keep it on a moment to read
    S.dirty = true;
    logLine(S.locked ? "UI: message alert (locked: shown on lock screen)" : "UI: message alert");
}

void onTransmit(bool on) {
    if (!S.begun) return;
    if (on) { S.txOffAt = 0; if (!S.m->txActive) { S.m->txActive = true; S.dirty = true; } }
    else if (S.m->txActive) S.txOffAt = S.txOnAt + 1500 > nowMs() ? S.txOnAt + 1500 : nowMs() + 300;   // stays lit long enough to see
    if (on) S.txOnAt = nowMs();
}

void onMessageTransmitted(const char* to, const char* text, const char* msgId) {
    if (!S.begun) return;
    TdMessage* best = nullptr;           // the newest outgoing message to `to` with this text that is not out yet
    for (int k = 0; k < TD_MAX_MSGS; k++) {
        TdMessage& mm = S.m->msgs[k];
        if (mm.used && mm.outgoing && !mm.sentS && sEqI(mm.peer, to) && sEq(mm.text, text) && (!best || mm.atS >= best->atS)) best = &mm;
    }
    if (!best) return;
    best->sentS = nowS();
    sCopy(best->msgId, msgId ? msgId : "", sizeof(best->msgId));
    if (best->state == TDM_SENDING) best->state = TDM_SENT;
    S.dirty = true;
}

void onAck(const char* from, const char* msgId, bool ok) {
    if (!S.begun) return;
    TdMessage* best = nullptr;
    TdMessage* exact = nullptr;
    for (int k = 0; k < TD_MAX_MSGS; k++) {          // the message with this number, else the newest one to them
        TdMessage& mm = S.m->msgs[k];
        if (!mm.used || !mm.outgoing || !sEqI(mm.peer, from)) continue;
        if (msgId && msgId[0] && mm.msgId[0]) {        // numbers repeat after a reflash: the newest with it
            if (sEq(mm.msgId, msgId) && (!exact || mm.atS >= exact->atS)) exact = &mm;
            continue;
        }
        if (!best || mm.atS >= best->atS) best = &mm;
    }
    if (exact) best = exact;
    if (!best || best->state == TDM_ACKED) return;
    best->state = ok ? TDM_ACKED : TDM_FAILED;
    if (ok) { best->ackS = nowS(); if (!best->sentS) best->sentS = best->ackS; }
    S.dirty = true;
}

void onOutgoingState(const char* to, uint8_t state) {
    TdMessage* best = nullptr;
    for (int k = 0; k < TD_MAX_MSGS; k++) {
        TdMessage& mm = S.m->msgs[k];
        if (mm.used && mm.outgoing && sEqI(mm.peer, to) && (!best || mm.atS >= best->atS)) best = &mm;
    }
    if (best) { best->state = state; if (state == TDM_ACKED && !best->ackS) best->ackS = nowS(); S.dirty = true; }
}

void onStationHeard(const char* call, int32_t distM, int16_t bearing, int16_t rssi, int8_t snr, const char* comment,
                    char symTable, char symCode) {
    if (!S.begun) return;
    TdStation* st = findStation(call);
    bool isNew = false;
    if (!st) {
        isNew = true;
        uint32_t oldest = 0xFFFFFFFFu;
        for (int k = 0; k < TD_MAX_STATIONS; k++) {
            if (!S.m->stations[k].used) { st = &S.m->stations[k]; break; }
            if (S.m->stations[k].heardAtS < oldest) { oldest = S.m->stations[k].heardAtS; st = &S.m->stations[k]; }
        }
    } else if (nowS() - st->heardAtS > 1800) {
        isNew = true;
    }
    sCopy(st->call, call, sizeof(st->call));
    sCopy(st->comment, comment ? comment : "", sizeof(st->comment));
    st->distM = distM;
    st->bearing = bearing;
    st->rssi = rssi;
    st->snr = snr;
    if (symCode > 0x20 && symCode < 0x7f) { st->symTable = symTable ? symTable : '/'; st->symCode = symCode; }
    else if (isNew) { st->symTable = 0; st->symCode = 0; }
    st->heardAtS = nowS();
    st->used = true;
    S.m->rxCount++;
    if (isNew) {
        char body[48]; SB b(body, sizeof(body)); fmtDist(b, distM);
        if (bearing >= 0) b.c(' ').s(compass(bearing));
        b.s("  RSSI ").i(rssi);
        char title[24]; SB t(title, sizeof(title)); t.s("Heard ").s(call);
        addNotif(TDN_STATION, title, body, call);
        if (S.m->settings.soundStation) playSound(SE_STATION);
    }
    S.dirty = true;
}

void onBeaconSent() {
    if (!S.begun) return;
    S.m->lastBeaconS = nowS();
    S.m->txCount++;
    if (!S.locked) toast("Beacon sent");
    if (S.m->settings.soundTx) playSound(SE_TX);
    S.dirty = true;
}

void onLowBattery() {
    if (!S.begun) return;
    char body[32]; SB b(body, sizeof(body)); b.i(S.m->battPct).s("% - ").f(S.m->battV, 2).s(" V");
    addNotif(TDN_BATTERY, "Low battery", body, nullptr);
    if (S.m->settings.soundLowBatt) playSound(SE_LOWBATT);
    if (S.locked) lockedWake(8000); else toast("Low battery");
    S.dirty = true;
}

void onGpsFix(bool fix) {
    if (!S.begun) return;
    S.m->gpsFix = fix;
    addNotif(TDN_GPS, fix ? "GPS fix acquired" : "GPS fix lost", fix ? "Beaconing resumes" : "Beacons paused until a fix", nullptr);
    S.dirty = true;
}

void onBluetooth(bool connected) {
    if (!S.begun) return;
    S.m->btConnected = connected;
    addNotif(TDN_BT, connected ? "Bluetooth connected" : "Bluetooth disconnected", connected ? "KISS / app link up" : "Link closed", nullptr);
    S.dirty = true;
}

bool tick() {
    if (!S.begun) return false;
    uint32_t n = nowMs();

    if (S.noteIdx < S.nNotes && (int32_t)(n - S.noteNext) >= 0) {
        const Note& nt = S.notes[S.noteIdx++];
        if (nt.hz && S.h && S.h->tone) S.h->tone(nt.hz, nt.ms, S.m->settings.volume, S.noteVoice);
        S.noteNext = n + nt.ms + 10;
    }
    if (S.kbFlashLeft > 0 && (int32_t)(n - S.kbFlashNext) >= 0) {
        S.kbFlashOn = !S.kbFlashOn;
        S.kbFlashLeft--;
        S.kbFlashNext = n + 180;
    }
    updateKbLight();

    if (S.btnDown && !S.btnLong && !S.btnSwallow) {
        uint32_t held = n - S.btnAt;
        if (S.locked) {
            S.dirty = true;
            if (held >= UNLOCK_HOLD_MS) { S.btnLong = true; doUnlock(); }
        } else if (held >= LONG_PRESS_MS && hasLongAction()) {
            S.btnLong = true;
            longAction();
        }
    }
    if (!S.locked && S.touching && !S.dragged && !S.touchLong && !S.swallowTouch && n - S.touchAt >= LONG_PRESS_MS && touchLongTarget(S.tx0, S.ty0)) {
        S.touchLong = true;
        longAction();
    }

    if (S.lockingAt) {
        S.dirty = true;
        if (n - S.lockingAt >= LOCKING_MS) doLock();
    }

    if (S.locked) {
        if (S.screenOn && (int32_t)(n - S.lockWakeUntil) >= 0 && !S.btnDown) setScreen(false);
    } else {
        uint32_t to = timeoutMs();
        if (to && S.screenOn && !S.booting && n - S.lastInput > to && !S.pop && S.screen != SCR_FIND) {
            S.locked = true;            // silent lock: the next input shows the lock screen, hold to unlock
            S.editing = false;
            S.lockWakeUntil = n;
            setScreen(false);
            logLine("UI: screen off, locked");
        }
    }

    if (S.pop == POP_MSG && S.popUntil && (int32_t)(n - S.popUntil) >= 0) { S.pop = POP_NONE; S.dirty = true; }
    if (S.txOffAt && (int32_t)(n - S.txOffAt) >= 0) { S.txOffAt = 0; S.m->txActive = false; S.dirty = true; }
    if (S.toast[0] && (int32_t)(n - S.toastUntil) >= 0) { S.toast[0] = 0; S.dirty = true; }

    uint32_t half = n / 500;
    if (half != S.lastHalf) {
        S.lastHalf = half;
        bool cursor = S.screen == SCR_THREAD || S.screen == SCR_NEWMSG || S.screen == SCR_FORM;
        if (cursor || (half % 2) == 0 || S.booting) S.dirty = true;
    }
    return S.dirty && S.screenOn;
}

void render(TdGfx& g) {
    G = &g;
    S.dirty = false;
    g.clearClip();
    if (T_GRAD) for (int y = 0; y < TD_H; y++) g.hLine(0, y, TD_W, bgAt(y));
    else g.fill(C_BG);
    if (S.booting) { drawBoot(); return; }
    if (S.locked) { drawLockScreen(); return; }
    switch (S.screen) {
        case SCR_HOME: drawHome(); break;
        case SCR_MSGS: drawMsgs(); break;
        case SCR_NEAR: drawNear(); break;
        case SCR_ALERTS: drawAlerts(); break;
        case SCR_SETUP: drawSetup(); break;
        case SCR_THREAD: drawThread(); break;
        case SCR_NEWMSG: drawNewMsg(); break;
        case SCR_PROFILES: drawProfiles(); break;
        case SCR_FORM: drawForm(); break;
        case SCR_FIND: drawFinder(); break;
        default: break;
    }
    drawStatusBar();
    drawTabBar();
    if (S.toast[0]) drawToast();
    if (S.pop) drawPopup();
    if (S.lockingAt) drawLocking();
}

} // namespace TDUI

#endif
