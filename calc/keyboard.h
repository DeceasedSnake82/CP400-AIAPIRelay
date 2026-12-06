#pragma once
#include <stdint.h>

// On-screen QWERTY keyboard (touch).
namespace kb {

enum Action : uint8_t { NONE, CHAR, SHIFT, BACKSPACE, LAYER, SPACE, SEND, HIDE };
enum Layer : uint8_t { LETTERS = 0, NUMBERS = 1, SYMBOLS = 2 };

struct Key {
    Action action;
    uint8_t value;     // character (CHAR) or target layer (LAYER)
    int16_t x, y, w, h;
    const char *label; // label override (special keys)
};

constexpr int HEIGHT = 196;  // total keyboard height in px
constexpr int MAX_KEYS = 40;

extern Layer layer;
extern uint8_t shift;  // 0 off, 1 one-shot, 2 caps lock

// Builds the key list for the current layer; keyboard top edge at y0.
int layout(int y0, Key *out);
// Returns the key index under (x, y) or -1.
int hit(const Key *keys, int n, int x, int y);
// Character a CHAR key produces with the current shift state.
uint8_t charFor(const Key &k);

}  // namespace kb
