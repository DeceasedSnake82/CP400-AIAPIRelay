#include "font.h"
#include "font_pack.h"
#include "mem.h"

Font font_body, font_bold, font_key, font_small, font_title;

namespace fonts {

static uint8_t *raw = nullptr;
static Glyph *glyphs = nullptr;

// LZSS, format described in tools/pack_fonts.py.
static bool unpack(const uint8_t *src, uint32_t srcLen, uint8_t *dst, uint32_t size) {
    uint32_t i = 0, o = 0;
    while (o < size) {
        if (i >= srcLen) return false;
        uint8_t flags = src[i++];
        for (int bit = 0; bit < 8 && o < size; ++bit) {
            if (flags & (1 << bit)) {
                if (i >= srcLen) return false;
                dst[o++] = src[i++];
            } else {
                if (i + 1 >= srcLen) return false;
                uint32_t b0 = src[i], b1 = src[i + 1];
                i += 2;
                uint32_t d = ((b0 << 4) | (b1 >> 4)) + 1, n = (b1 & 15) + 3;
                if (d > o) return false;
                while (n-- && o < size) { dst[o] = dst[o - d]; ++o; }
            }
        }
    }
    return true;
}

bool init() {
    if (raw) return true;
    uint32_t total = 0;
    for (int f = 0; f < FONT_COUNT; ++f) total += fontInfo[f].count;
    raw = (uint8_t *)memAlloc(FONT_RAW_SIZE);
    glyphs = (Glyph *)memAlloc(total * sizeof(Glyph));
    if (!raw || !glyphs || !unpack(fontPack, sizeof(fontPack), raw, FONT_RAW_SIZE)) {
        release();
        return false;
    }
    Font *const all[FONT_COUNT] = {&font_body, &font_bold, &font_key, &font_small, &font_title};
    const uint8_t *p = raw;
    Glyph *g = glyphs;
    for (int f = 0; f < FONT_COUNT; ++f) {
        const FontInfo &fi = fontInfo[f];
        Font &ft = *all[f];
        ft.lineHeight = fi.lineHeight;
        ft.ascent = fi.ascent;
        ft.count = fi.count;
        ft.glyphs = g;
        for (int k = 0; k < fi.count; ++k, p += 7, ++g) {
            g->off = (uint32_t)(p[0] << 8 | p[1]);
            g->adv = p[2];
            g->xo = (int8_t)p[3];
            g->yo = (int8_t)p[4];
            g->w = p[5];
            g->h = p[6];
        }
        ft.bits = p;
        p += fi.bitsLen;
    }
    return true;
}

uint32_t rawHash() {
    uint32_t h = 0;
    for (uint32_t i = 0; raw && i < FONT_RAW_SIZE; ++i) h = h * 31 + raw[i];
    return h;
}
bool rawHashOk() { return raw && rawHash() == FONT_RAW_HASH; }

void release() {
    memFree(raw);
    memFree(glyphs);
    raw = nullptr;
    glyphs = nullptr;
    Font *const all[FONT_COUNT] = {&font_body, &font_bold, &font_key, &font_small, &font_title};
    for (Font *f : all) *f = Font{};
}

}  // namespace fonts
