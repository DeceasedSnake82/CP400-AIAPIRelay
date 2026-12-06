#pragma once
#include <stdint.h>
#include "keyboard.h"

// Application state and logic. No direct SDK calls except through lnk:: (transport),
// so the whole app also runs in the host simulator (calc/host).
namespace app {

enum Screen : uint8_t { CHAT, MENU, DIAG, HELP };
enum Reply : uint8_t { R_IDLE, R_WAITING, R_STREAMING };

constexpr int INPUT_CAP = 1500;
constexpr int HEADER_H = 54;

struct Layout {
    int kbTop;              // y of the keyboard (H if hidden)
    int inputTop, inputH;   // input bar
    int chatTop, chatBottom;
    int inputLines;
    int nKeys;
    kb::Key keys[kb::MAX_KEYS];
};

struct State {
    Screen screen;
    bool kbVisible;
    char input[INPUT_CAP + 1];
    int inputLen;

    // chat scrolling: px scrolled up from the bottom (0 = follow newest)
    int scroll;
    int contentH;

    uint32_t now;  // ms, approximate

    // link session
    bool connected;
    uint32_t lastRx, lastPingSent, lastHelloSent;
    char model[48];
    char status[48];
    Reply reply;
    int replyMsg;
    uint32_t ackPending;
    uint32_t framesIn, framesOut;

    // touch tracking
    bool touching;
    int touchKey;       // keyboard key index pressed, -1 none
    bool touchInChat;
    int touchStartX, touchStartY, touchLastY;
    bool dragged;
    uint32_t touchDownAt, lastRepeat;
    int flashKey;       // key to highlight
    uint32_t flashUntil;

    // misc
    bool quitArmed;
    uint32_t quitArmedAt;
    bool wantQuit;
    bool wantConnect;   // main loop should (re)open the link
    char toast[64];
    uint32_t toastUntil;
    bool dirty;
    int menuSel;
};

extern State s;
extern Layout L;

void init();
void computeLayout();

// input
void onKey(uint16_t keycode);
void onTouch(int dir, int x, int y);

// advance time; returns true if something animates (needs another frame soon)
bool tick(uint32_t dtMs);

// link I/O: read and handle frames, flush queued output. Call every loop.
void pumpLink();
void onLinkOpened();

void toast(const char *msg);
void newChat();
void sendInput();
void cancelReply(const char *why);

}  // namespace app
