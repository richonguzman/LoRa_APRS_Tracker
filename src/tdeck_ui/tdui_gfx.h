/* T-Deck Plus UI - minimal graphics over a 320x240 RGB565 buffer.
 * Shared by the firmware (TTGO_T_DECK_PLUS) and the browser simulator (TDUI_SIM).
 * No Arduino, no STL, no heap: the same pixels on the device and in the browser.
 * GPL-3.0-or-later, as the rest of LoRa APRS Tracker.
 */
#ifndef TDUI_GFX_H_
#define TDUI_GFX_H_

#include <stdint.h>
#include <stddef.h>

#ifdef TDUI_SIM
    #define TDUI_PROGMEM
#else
    #define TDUI_PROGMEM    // ESP32: const data already lives in flash
#endif

#define TD_W    320
#define TD_H    240

struct TdGlyph {
    uint32_t    off;
    uint8_t     w, h;
    int8_t      xo, yo;
    uint8_t     adv;
};

struct TdFont {
    const uint8_t*  data;
    const TdGlyph*  glyphs;
    uint8_t         first, last;
    uint8_t         line;       // line height in px
    uint8_t         ascent;
};

enum TdAlign { TD_LEFT = 0, TD_CENTER = 1, TD_RIGHT = 2 };

static constexpr uint16_t tdRGB(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

class TdGfx {
public:
    // swapBytes: store pixels byte-swapped (TFT_eSPI sprite buffers on the ESP32 are).
    void    begin(uint16_t* buffer, bool swapBytes);
    void    setClip(int x, int y, int w, int h);
    void    clearClip();

    void    fill(uint16_t c);
    void    fillRect(int x, int y, int w, int h, uint16_t c);
    void    blendRect(int x, int y, int w, int h, uint16_t c, uint8_t alpha);   // alpha 0..255
    void    hLine(int x, int y, int w, uint16_t c);
    void    vLine(int x, int y, int h, uint16_t c);
    void    rect(int x, int y, int w, int h, uint16_t c);
    void    fillRoundRect(int x, int y, int w, int h, int r, uint16_t c);
    void    roundRect(int x, int y, int w, int h, int r, uint16_t c);
    void    fillCircle(int cx, int cy, int r, uint16_t c);
    void    circle(int cx, int cy, int r, uint16_t c);
    void    line(int x0, int y0, int x1, int y1, uint16_t c);
    void    fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c);

    // Icon: rows of '#'/'+'/'.' ('+' = half alpha), drawn at scale 1.
    void    icon(const char* const* rows, int nRows, int x, int y, uint16_t c);

    // Text. y is the TOP of the line box. Returns the x after the last glyph.
    int     text(const TdFont& f, const char* s, int x, int y, uint16_t c, TdAlign a = TD_LEFT);
    int     textWidth(const TdFont& f, const char* s);
    // Draws s, cut with "..." to fit maxW.
    void    textFit(const TdFont& f, const char* s, int x, int y, int maxW, uint16_t c);

    void    arcSide(int cx, int cy, int r, int thick, int dir, uint16_t c);
    static const TdGlyph* glyph(const TdFont& f, uint8_t ch);   // null when the font lacks it

    void    pixel(int x, int y, uint16_t c);
    void    blendPixel(int x, int y, uint16_t c, uint8_t alpha);
    static uint16_t blend565(uint16_t fg, uint16_t bg, uint8_t alpha);   // plain RGB565 in and out

private:
    uint16_t*   buf     = nullptr;
    bool        swap    = false;
    int         cx0 = 0, cy0 = 0, cx1 = TD_W, cy1 = TD_H;

    inline uint16_t enc(uint16_t c) const { return swap ? (uint16_t)((c >> 8) | (c << 8)) : c; }
    inline uint16_t dec(uint16_t c) const { return enc(c); }
};

#endif
