#include "gfx.h"

#include <sdk/os/lcd.h>

#include "font_data.h"

namespace gfx {

uint16_t *vram;

static int cx0 = 0, cy0 = 0, cx1 = W, cy1 = H;

void init() { vram = LCD_GetVRAMAddress(); }

void setClip(int x0, int y0, int x1, int y1) {
    cx0 = x0 < 0 ? 0 : x0;
    cy0 = y0 < 0 ? 0 : y0;
    cx1 = x1 > W ? W : x1;
    cy1 = y1 > H ? H : y1;
}
void resetClip() { cx0 = 0; cy0 = 0; cx1 = W; cy1 = H; }

uint16_t mix(uint16_t c0, uint16_t c1, int a) {
    if (a <= 0) return c0;
    if (a >= 15) return c1;
    int r0 = c0 >> 11, g0 = (c0 >> 5) & 63, b0 = c0 & 31;
    int r1 = c1 >> 11, g1 = (c1 >> 5) & 63, b1 = c1 & 31;
    int r = (r0 * (15 - a) + r1 * a + 7) / 15;
    int g = (g0 * (15 - a) + g1 * a + 7) / 15;
    int b = (b0 * (15 - a) + b1 * a + 7) / 15;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static inline void span(uint16_t *p, int n, uint16_t c) {
    // align to 4 bytes, then 32-bit stores (two pixels each)
    if (n <= 0) return;
    if ((reinterpret_cast<uintptr_t>(p) & 2) != 0) { *p++ = c; --n; }
    typedef uint32_t __attribute__((may_alias)) u32a;
    u32a *q = reinterpret_cast<u32a *>(p);
    const uint32_t pair = ((uint32_t)c << 16) | c;
    int m = n >> 1;
    while (m--) *q++ = pair;
    if (n & 1) *reinterpret_cast<uint16_t *>(q) = c;
}

void fill(int x, int y, int w, int h, uint16_t c) {
    int x0 = x < cx0 ? cx0 : x, y0 = y < cy0 ? cy0 : y;
    int x1 = x + w > cx1 ? cx1 : x + w, y1 = y + h > cy1 ? cy1 : y + h;
    if (x1 <= x0 || y1 <= y0) return;
    for (int yy = y0; yy < y1; ++yy) span(vram + yy * W + x0, x1 - x0, c);
}

void clear(uint16_t c) { span(vram, W * H, c); }
void hline(int x, int y, int w, uint16_t c) { fill(x, y, w, 1, c); }
void vline(int x, int y, int h, uint16_t c) { fill(x, y, 1, h, c); }
void frame(int x, int y, int w, int h, uint16_t c) {
    hline(x, y, w, c); hline(x, y + h - 1, w, c);
    vline(x, y, h, c); vline(x + w - 1, y, h, c);
}

static inline void blendPixel(int x, int y, uint16_t c, int a) {
    if (x < cx0 || x >= cx1 || y < cy0 || y >= cy1 || a <= 0) return;
    uint16_t *p = vram + y * W + x;
    *p = mix(*p, c, a);
}

// Coverage (0..15) of pixel (i,j) inside the quarter circle of radius r centred at (r,r),
// for the corner pixel grid 0..r-1. 4x4 supersampling, integers only.
static int cornerCoverage(int i, int j, int r) {
    int inside = 0;
    const int R = r * 8;  // units of 1/8 pixel
    for (int sy = 0; sy < 4; ++sy)
        for (int sx = 0; sx < 4; ++sx) {
            int px = i * 8 + sx * 2 + 1, py = j * 8 + sy * 2 + 1;
            int dx = R - px, dy = R - py;
            if (dx * dx + dy * dy <= R * R) ++inside;
        }
    return inside == 16 ? 15 : inside;  // 0..15
}

void roundRect(int x, int y, int w, int h, int r, uint16_t c) {
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    if (r <= 0) { fill(x, y, w, h, c); return; }
    fill(x, y + r, w, h - 2 * r, c);
    for (int j = 0; j < r; ++j) {
        // find first fully covered column in this corner row
        int full = r;
        for (int i = 0; i < r; ++i) {
            int a = cornerCoverage(i, j, r);
            if (a >= 15) { full = i; break; }
            if (a > 0) {
                blendPixel(x + i, y + j, c, a);
                blendPixel(x + w - 1 - i, y + j, c, a);
                blendPixel(x + i, y + h - 1 - j, c, a);
                blendPixel(x + w - 1 - i, y + h - 1 - j, c, a);
            }
        }
        fill(x + full, y + j, w - 2 * full, 1, c);
        fill(x + full, y + h - 1 - j, w - 2 * full, 1, c);
    }
}

void disc(int cx, int cy, int r, uint16_t c) { roundRect(cx - r, cy - r, 2 * r, 2 * r, r, c); }

void thickLine(int x0, int y0, int x1, int y1, int t, uint16_t c) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    int h = t / 2;
    for (;;) {
        fill(x0 - h, y0 - h, t, t, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

int charWidth(const Font &f, uint8_t c) { return glyphFor(f, c).adv; }

int textWidth(const Font &f, const char *s, int len) {
    int w = 0;
    for (int i = 0; i < len; ++i) w += glyphFor(f, (uint8_t)s[i]).adv;
    return w;
}
int textWidth(const Font &f, const char *s) {
    int w = 0;
    while (*s) w += glyphFor(f, (uint8_t)*s++).adv;
    return w;
}

static void drawGlyph(const Font &f, const Glyph &g, int x, int y, uint16_t c) {
    const int gx = x + g.xo, gy = y + g.yo;
    if (gx >= cx1 || gy >= cy1 || gx + g.w <= cx0 || gy + g.h <= cy0) return;
    const uint8_t *p = f.bits + g.off;
    const int stride = (g.w + 1) >> 1;
    for (int j = 0; j < g.h; ++j) {
        int yy = gy + j;
        if (yy < cy0 || yy >= cy1) continue;
        const uint8_t *row = p + j * stride;
        uint16_t *dst = vram + yy * W;
        for (int i = 0; i < g.w; ++i) {
            int a = (i & 1) ? (row[i >> 1] & 15) : (row[i >> 1] >> 4);
            if (!a) continue;
            int xx = gx + i;
            if (xx < cx0 || xx >= cx1) continue;
            dst[xx] = (a == 15) ? c : mix(dst[xx], c, a);
        }
    }
}

int text(const Font &f, int x, int y, const char *s, int len, uint16_t c) {
    for (int i = 0; i < len; ++i) {
        const Glyph &g = glyphFor(f, (uint8_t)s[i]);
        if (g.w) drawGlyph(f, g, x, y, c);
        x += g.adv;
    }
    return x;
}
int text(const Font &f, int x, int y, const char *s, uint16_t c) {
    int n = 0;
    while (s[n]) ++n;
    return text(f, x, y, s, n, c);
}
void textCentered(const Font &f, int cx, int y, const char *s, uint16_t c) {
    text(f, cx - textWidth(f, s) / 2, y, s, c);
}

int fmtInt(char *out, long v) {
    char tmp[16];
    int n = 0;
    bool neg = v < 0;
    unsigned long u = neg ? (unsigned long)(-v) : (unsigned long)v;
    do { tmp[n++] = (char)('0' + u % 10); u /= 10; } while (u && n < 15);
    int k = 0;
    if (neg) out[k++] = '-';
    while (n) out[k++] = tmp[--n];
    out[k] = 0;
    return k;
}

int fmtHex2(char *out, uint8_t v) {
    static const char hx[] = "0123456789ABCDEF";
    out[0] = hx[v >> 4];
    out[1] = hx[v & 15];
    return 2;
}

}  // namespace gfx
