#include "keyboard.h"
#include "font.h"

namespace kb {

Layer layer = LETTERS;
uint8_t shift = 1;  // capitalise the first letter

static const uint8_t ROW_LETTERS[3][11] = {
    {'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', 0},
    {'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', 0, 0},
    {'z', 'x', 'c', 'v', 'b', 'n', 'm', 0, 0, 0, 0},
};
static const uint8_t ROW_NUMBERS[3][11] = {
    {'1', '2', '3', '4', '5', '6', '7', '8', '9', '0', 0},
    {'-', '/', ':', ';', '(', ')', '+', '=', '"', '@', 0},
    {'.', ',', '?', '!', '\'', '*', '^', 0, 0, 0, 0},
};
static const uint8_t ROW_SYMBOLS[3][11] = {
    {'[', ']', '{', '}', '#', '%', '_', '\\', '|', '~', 0},
    {'<', '>', '&', '$', ch::PI, ch::SQRT, ch::SQ, ch::DEG, ch::THETA, ch::INF, 0},
    {ch::LE, ch::GE, ch::NE, ch::APPROX, ch::PLUSMINUS, ch::INTEGRAL, ch::DELTA, 0, 0, 0, 0},
};

static int rowLen(const uint8_t *r) {
    int n = 0;
    while (n < 11 && r[n]) ++n;
    return n;
}

int layout(int y0, Key *out) {
    const uint8_t(*rows)[11] = layer == LETTERS ? ROW_LETTERS : layer == NUMBERS ? ROW_NUMBERS : ROW_SYMBOLS;
    const int pad = 3, gap = 5;
    const int keyH = 42;
    const int unit = 32;  // 10 keys * 32 = 320
    int n = 0;
    int y = y0 + 8;
    for (int r = 0; r < 3; ++r) {
        int len = rowLen(rows[r]);
        int x;
        if (r < 2) {
            x = (320 - len * unit) / 2;
        } else {
            // row 3: [shift / layer] keys [backspace]
            int side = (320 - len * unit) / 2;
            Key &k = out[n++];
            if (layer == LETTERS) { k.action = SHIFT; k.value = 0; k.label = nullptr; }
            else { k.action = LAYER; k.value = layer == NUMBERS ? SYMBOLS : NUMBERS; k.label = layer == NUMBERS ? "#+=" : "123"; }
            k.x = pad; k.y = y; k.w = side - pad - gap; k.h = keyH;
            x = side;
        }
        for (int i = 0; i < len; ++i) {
            Key &k = out[n++];
            k.action = CHAR;
            k.value = rows[r][i];
            k.label = nullptr;
            k.x = x + i * unit + gap / 2;
            k.y = y;
            k.w = unit - gap;
            k.h = keyH;
        }
        if (r == 2) {
            int side = (320 - len * unit) / 2;
            Key &k = out[n++];
            k.action = BACKSPACE; k.value = 0; k.label = nullptr;
            k.x = 320 - side + gap; k.y = y; k.w = side - pad - gap; k.h = keyH;
        }
        y += keyH + 6;
    }
    // bottom row: [123/ABC] [,] [space] [.] [send]
    struct B { Action a; uint8_t v; int w; const char *label; };
    B bottom[5] = {
        {LAYER, (uint8_t)(layer == LETTERS ? NUMBERS : LETTERS), 52, layer == LETTERS ? "123" : "ABC"},
        {CHAR, ',', 34, nullptr},
        {SPACE, ' ', 0, "space"},
        {CHAR, '.', 34, nullptr},
        {SEND, 0, 64, nullptr},
    };
    int fixed = 0;
    for (auto &b : bottom) fixed += b.w;
    int spaceW = 320 - 2 * pad - fixed - 4 * gap;
    int x = pad;
    for (auto &b : bottom) {
        Key &k = out[n++];
        k.action = b.a; k.value = b.v; k.label = b.label;
        k.w = b.w ? b.w : spaceW;
        k.x = x; k.y = y; k.h = keyH;
        x += k.w + gap;
    }
    return n;
}

int hit(const Key *keys, int n, int x, int y) {
    // generous: nearest key in the touched row, gaps included
    int best = -1, bestD = 1 << 30;
    for (int i = 0; i < n; ++i) {
        const Key &k = keys[i];
        if (y < k.y - 3 || y >= k.y + k.h + 3) continue;
        int d = x < k.x ? k.x - x : (x >= k.x + k.w ? x - (k.x + k.w - 1) : 0);
        if (d < bestD) { bestD = d; best = i; }
    }
    return bestD <= 6 ? best : -1;
}

uint8_t charFor(const Key &k) {
    uint8_t c = k.value;
    if (layer == LETTERS && shift && c >= 'a' && c <= 'z') c = (uint8_t)(c - 'a' + 'A');
    return c;
}

}  // namespace kb
