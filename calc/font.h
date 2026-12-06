#pragma once
#include <stdint.h>

// 4-bit antialiased proportional bitmap font (see tools/gen_font.py).
struct Glyph {
    uint32_t off;  // byte offset into bits
    uint8_t adv;   // pen advance in pixels
    int8_t xo;     // ink x offset from the pen position
    int8_t yo;     // ink y offset from the top of the line box
    uint8_t w, h;  // ink size; rows are (w+1)/2 bytes, high nibble first
};

struct Font {
    uint8_t lineHeight;
    uint8_t ascent;
    uint16_t count;
    const Glyph *glyphs;
    const uint8_t *bits;
};

// Unpacked from font_pack.h into heap memory by fonts::init() (see tools/pack_fonts.py).
extern Font font_body, font_bold, font_key, font_small, font_title;

namespace fonts {
bool init();     // false if out of memory
void release();
bool rawHashOk();  // tests: unpacked bytes match the packer's input
}

// Characters: 0x20-0x7E are ASCII, 0x80+ are the extra symbols (bridge/charmap.py).
namespace ch {
constexpr uint8_t PI = 0x80, SQRT = 0x81, DEG = 0x82, SQ = 0x83, CUBE = 0x84, LE = 0x85, GE = 0x86,
                  NE = 0x87, APPROX = 0x88, BULLET = 0x89, TIMES = 0x8A, DIVIDE = 0x8B, THETA = 0x8C,
                  INF = 0x8D, DELTA = 0x8E, PLUSMINUS = 0x8F, ARROW = 0x90, ALPHA = 0x91, BETA = 0x92,
                  LAMBDA = 0x93, MU = 0x94, SIGMA = 0x95, BIGSIGMA = 0x96, INTEGRAL = 0x97,
                  ELLIPSIS = 0x98, EMDASH = 0x99;
}

inline const Glyph &glyphFor(const Font &f, uint8_t c) {
    unsigned i;
    if (c >= 0x20 && c < 0x7F)
        i = c - 0x20;
    else if (c >= 0x80 && (unsigned)(c - 0x80) < (unsigned)(f.count - 95))
        i = 95 + (c - 0x80);
    else
        i = '?' - 0x20;
    return f.glyphs[i];
}
