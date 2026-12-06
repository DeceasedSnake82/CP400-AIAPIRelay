#pragma once
#include <stdint.h>
#include "font.h"

namespace gfx {

constexpr int W = 320;
constexpr int H = 528;

extern uint16_t *vram;
void init();

constexpr uint16_t rgb(int r, int g, int b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// a = 0..15 (0 = all c0, 15 = all c1)
uint16_t mix(uint16_t c0, uint16_t c1, int a);

// Everything below clips to the clip rectangle (default: whole screen).
void setClip(int x0, int y0, int x1, int y1);  // x1/y1 exclusive
void resetClip();

void fill(int x, int y, int w, int h, uint16_t c);
void clear(uint16_t c);
void hline(int x, int y, int w, uint16_t c);
void vline(int x, int y, int h, uint16_t c);
void frame(int x, int y, int w, int h, uint16_t c);
// Filled rounded rectangle with antialiased corners.
void roundRect(int x, int y, int w, int h, int r, uint16_t c);
// Antialiased filled circle.
void disc(int cx, int cy, int r, uint16_t c);
// Thick line from (x0,y0) to (x1,y1) (no AA, square brush).
void thickLine(int x0, int y0, int x1, int y1, int t, uint16_t c);

// Text. y is the top of the line box. Returns the x after the last glyph.
int text(const Font &f, int x, int y, const char *s, int len, uint16_t c);
int text(const Font &f, int x, int y, const char *s, uint16_t c);
int textWidth(const Font &f, const char *s, int len);
int textWidth(const Font &f, const char *s);
int charWidth(const Font &f, uint8_t c);
void textCentered(const Font &f, int cx, int y, const char *s, uint16_t c);

// Small helpers for numbers
int fmtInt(char *out, long v);         // returns length
int fmtHex2(char *out, uint8_t v);     // 2 chars

}  // namespace gfx
