/* T-Deck Plus UI - graphics primitives. See tdui_gfx.h. GPL-3.0-or-later. */
#if (defined(TTGO_T_DECK_PLUS) && defined(TDECK_UI)) || defined(TDUI_SIM)

#include "tdui_gfx.h"

#if defined(TTGO_T_DECK_PLUS) && !defined(TDUI_SIM)
#pragma GCC optimize("O2")      // upstream builds with -Os; the UI's pixel loops need speed
#endif

static inline int tdMin(int a, int b) { return a < b ? a : b; }
static inline int tdMax(int a, int b) { return a > b ? a : b; }
static inline float tdClamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

void TdGfx::begin(uint16_t* buffer, bool swapBytes) {
    buf = buffer;
    swap = swapBytes;
    clearClip();
}

void TdGfx::setClip(int x, int y, int w, int h) {
    cx0 = tdMax(0, x);
    cy0 = tdMax(0, y);
    cx1 = tdMin(TD_W, x + w);
    cy1 = tdMin(TD_H, y + h);
}

void TdGfx::clearClip() {
    cx0 = 0; cy0 = 0; cx1 = TD_W; cy1 = TD_H;
}

void TdGfx::pixel(int x, int y, uint16_t c) {
    if (x < cx0 || y < cy0 || x >= cx1 || y >= cy1) return;
    buf[y * TD_W + x] = enc(c);
}

void TdGfx::blendPixel(int x, int y, uint16_t c, uint8_t alpha) {
    if (alpha == 0) return;
    if (x < cx0 || y < cy0 || x >= cx1 || y >= cy1) return;
    uint16_t* p = &buf[y * TD_W + x];
    if (alpha >= 250) { *p = enc(c); return; }
    *p = enc(blend565(c, dec(*p), alpha));
}

// RGB565 blend with 5-bit alpha: all three channels at once, no divides.
uint16_t TdGfx::blend565(uint16_t fg, uint16_t bg, uint8_t alpha) {
    uint32_t a = ((uint32_t)alpha + 4) >> 3;                    // 0..32
    uint32_t f = (fg | ((uint32_t)fg << 16)) & 0x07E0F81Fu;
    uint32_t b = (bg | ((uint32_t)bg << 16)) & 0x07E0F81Fu;
    uint32_t r = ((((f - b) * a) >> 5) + b) & 0x07E0F81Fu;
    return (uint16_t)(r | (r >> 16));
}

void TdGfx::fill(uint16_t c) {
    uint16_t e = enc(c);
    for (int i = 0; i < TD_W * TD_H; i++) buf[i] = e;
}

void TdGfx::fillRect(int x, int y, int w, int h, uint16_t c) {
    int x0 = tdMax(x, cx0), y0 = tdMax(y, cy0);
    int x1 = tdMin(x + w, cx1), y1 = tdMin(y + h, cy1);
    if (x0 >= x1 || y0 >= y1) return;
    uint16_t e = enc(c);
    for (int yy = y0; yy < y1; yy++) {
        uint16_t* p = &buf[yy * TD_W + x0];
        for (int xx = x0; xx < x1; xx++) *p++ = e;
    }
}

void TdGfx::blendRect(int x, int y, int w, int h, uint16_t c, uint8_t alpha) {
    int x0 = tdMax(x, cx0), y0 = tdMax(y, cy0);
    int x1 = tdMin(x + w, cx1), y1 = tdMin(y + h, cy1);
    if (alpha == 0 || x0 >= x1 || y0 >= y1) return;
    if (alpha >= 250) { fillRect(x0, y0, x1 - x0, y1 - y0, c); return; }
    for (int yy = y0; yy < y1; yy++) {
        uint16_t* p = &buf[yy * TD_W + x0];
        for (int xx = x0; xx < x1; xx++, p++) *p = enc(blend565(c, dec(*p), alpha));
    }
}

// Coverage of pixel (fx, fy) (pixel centre, relative to the circle centre) for radius r: 255 inside,
// 0 outside, sqrt only on the one-pixel anti-aliased edge.
static inline uint8_t tdCover(float fx, float fy, float r) {
    float d2 = fx * fx + fy * fy;
    float in = r - 0.5f, out = r + 0.5f;
    if (in > 0.0f && d2 <= in * in) return 255;
    if (d2 >= out * out) return 0;
    return (uint8_t)(tdClamp01(r - __builtin_sqrtf(d2) + 0.5f) * 255.0f);
}

void TdGfx::hLine(int x, int y, int w, uint16_t c) { fillRect(x, y, w, 1, c); }
void TdGfx::vLine(int x, int y, int h, uint16_t c) { fillRect(x, y, 1, h, c); }

void TdGfx::rect(int x, int y, int w, int h, uint16_t c) {
    hLine(x, y, w, c);
    hLine(x, y + h - 1, w, c);
    vLine(x, y, h, c);
    vLine(x + w - 1, y, h, c);
}

// Anti-aliased corner: fills (or strokes) the r x r corner square whose circle centre is (cx, cy).
// sx/sy = direction of the corner away from the centre (-1 or +1).
static void tdCorner(TdGfx& g, int cx, int cy, int r, int sx, int sy, uint16_t c, bool filled) {
    for (int dy = 0; dy < r; dy++) {
        for (int dx = 0; dx < r; dx++) {
            float fx = (float)dx + 0.5f, fy = (float)dy + 0.5f;
            int a = tdCover(fx, fy, (float)r);
            if (!filled) a -= tdCover(fx, fy, (float)r - 1.0f);
            if (a > 0) {
                int px = sx > 0 ? cx + dx : cx - 1 - dx;
                int py = sy > 0 ? cy + dy : cy - 1 - dy;
                g.blendPixel(px, py, c, (uint8_t)a);
            }
        }
    }
}

void TdGfx::fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) {
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    if (r <= 0) { fillRect(x, y, w, h, c); return; }
    fillRect(x + r, y, w - 2 * r, h, c);
    fillRect(x, y + r, r, h - 2 * r, c);
    fillRect(x + w - r, y + r, r, h - 2 * r, c);
    tdCorner(*this, x + r, y + r, r, -1, -1, c, true);
    tdCorner(*this, x + w - r, y + r, r, 1, -1, c, true);
    tdCorner(*this, x + r, y + h - r, r, -1, 1, c, true);
    tdCorner(*this, x + w - r, y + h - r, r, 1, 1, c, true);
}

void TdGfx::roundRect(int x, int y, int w, int h, int r, uint16_t c) {
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    if (r <= 0) { rect(x, y, w, h, c); return; }
    hLine(x + r, y, w - 2 * r, c);
    hLine(x + r, y + h - 1, w - 2 * r, c);
    vLine(x, y + r, h - 2 * r, c);
    vLine(x + w - 1, y + r, h - 2 * r, c);
    tdCorner(*this, x + r, y + r, r, -1, -1, c, false);
    tdCorner(*this, x + w - r, y + r, r, 1, -1, c, false);
    tdCorner(*this, x + r, y + h - r, r, -1, 1, c, false);
    tdCorner(*this, x + w - r, y + h - r, r, 1, 1, c, false);
}

void TdGfx::fillCircle(int cx, int cy, int r, uint16_t c) {
    for (int y = -r - 1; y <= r; y++) {
        for (int x = -r - 1; x <= r; x++) {
            uint8_t a = tdCover((float)x + 0.5f, (float)y + 0.5f, (float)r);
            if (a) blendPixel(cx + x, cy + y, c, a);
        }
    }
}

void TdGfx::circle(int cx, int cy, int r, uint16_t c) {
    for (int y = -r - 1; y <= r; y++) {
        for (int x = -r - 1; x <= r; x++) {
            float fx = (float)x + 0.5f, fy = (float)y + 0.5f;
            int a = (int)tdCover(fx, fy, (float)r) - (int)tdCover(fx, fy, (float)r - 1.0f);
            if (a > 0) blendPixel(cx + x, cy + y, c, (uint8_t)a);
        }
    }
}

void TdGfx::line(int x0, int y0, int x1, int y1, uint16_t c) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        pixel(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void TdGfx::fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) {
    // sort by y
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
    if (y1 > y2) { int t = y1; y1 = y2; y2 = t; t = x1; x1 = x2; x2 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
    if (y2 == y0) return;
    for (int y = y0; y <= y2; y++) {
        int xa = x0 + (x2 - x0) * (y - y0) / (y2 - y0);
        int xb;
        if (y < y1) xb = (y1 == y0) ? x1 : x0 + (x1 - x0) * (y - y0) / (y1 - y0);
        else        xb = (y2 == y1) ? x1 : x1 + (x2 - x1) * (y - y1) / (y2 - y1);
        if (xa > xb) { int t = xa; xa = xb; xb = t; }
        hLine(xa, y, xb - xa + 1, c);
    }
}

void TdGfx::icon(const char* const* rows, int nRows, int x, int y, uint16_t c) {
    for (int r = 0; r < nRows; r++) {
        const char* p = rows[r];
        for (int i = 0; p[i]; i++) {
            if (p[i] == '#') pixel(x + i, y + r, c);
            else if (p[i] == '+') blendPixel(x + i, y + r, c, 128);
        }
    }
}

const TdGlyph* TdGfx::glyph(const TdFont& f, uint8_t ch) {
    if (ch < f.first || ch > f.last) ch = '?';
    if (ch < f.first || ch > f.last) return nullptr;     // partial fonts (digits only) have no '?'
    return &f.glyphs[ch - f.first];
}

// Anti-aliased ring segment facing right (dir = 1) or left (dir = -1), +/- 45 degrees wide.
void TdGfx::arcSide(int cx, int cy, int r, int thick, int dir, uint16_t c) {
    for (int y = -r - 1; y <= r + 1; y++) {
        for (int x = 0; x <= r + 1; x++) {
            int ay = y < 0 ? -y : y;
            if (ay > x) continue;
            float fx = (float)x + 0.5f, fy = (float)y + 0.5f;
            float d = __builtin_sqrtf(fx * fx + fy * fy);
            float a = tdClamp01((float)r - d + 0.5f) - tdClamp01((float)(r - thick) - d + 0.5f);
            float edge = tdClamp01((float)x - (float)ay + 0.5f);   // soften the 45 degree cut
            a *= edge;
            if (a > 0.0f) blendPixel(cx + dir * x, cy + y, c, (uint8_t)(a * 255.0f));
        }
    }
}

int TdGfx::textWidth(const TdFont& f, const char* s) {
    int w = 0;
    for (; *s; s++) {
        const TdGlyph* g = TdGfx::glyph(f, (uint8_t)*s);
        if (g) w += g->adv;
    }
    return w;
}

int TdGfx::text(const TdFont& f, const char* s, int x, int y, uint16_t c, TdAlign a) {
    if (a != TD_LEFT) {
        int w = textWidth(f, s);
        x -= (a == TD_CENTER) ? w / 2 : w;
    }
    for (; *s; s++) {
        const TdGlyph* gp = TdGfx::glyph(f, (uint8_t)*s);
        if (!gp) continue;
        const TdGlyph& g = *gp;
        const uint8_t* d = f.data + g.off;
        int n = 0;
        for (int gy = 0; gy < g.h; gy++) {
            for (int gx = 0; gx < g.w; gx++, n++) {
                uint8_t v = d[n >> 1];
                uint8_t al = (n & 1) ? (v & 0x0F) : (v >> 4);
                if (al == 15) pixel(x + g.xo + gx, y + g.yo + gy, c);
                else if (al) blendPixel(x + g.xo + gx, y + g.yo + gy, c, (uint8_t)(al * 17));
            }
        }
        x += g.adv;
    }
    return x;
}

void TdGfx::textFit(const TdFont& f, const char* s, int x, int y, int maxW, uint16_t c) {
    if (textWidth(f, s) <= maxW) { text(f, s, x, y, c); return; }
    char tmp[96];
    int dots = textWidth(f, "...");
    int w = 0, n = 0;
    for (; s[n] && n < (int)sizeof(tmp) - 4; n++) {
        const TdGlyph* g = TdGfx::glyph(f, (uint8_t)s[n]);
        int adv = g ? g->adv : 0;
        if (w + adv + dots > maxW) break;
        w += adv;
        tmp[n] = s[n];
    }
    tmp[n] = '.'; tmp[n + 1] = '.'; tmp[n + 2] = '.'; tmp[n + 3] = 0;
    text(f, tmp, x, y, c);
}

#endif
