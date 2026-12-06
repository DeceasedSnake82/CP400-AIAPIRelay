#pragma once
#include <stdint.h>
#include "keyboard.h"

// Application state and logic. No direct SDK calls except through lnk:: (transport),
// so the whole app also runs in the host simulator (calc/host).
namespace app {

enum Screen : uint8_t { CHAT, MENU, DIAG, HELP, MODELS };
enum Reply : uint8_t { R_IDLE, R_WAITING, R_STREAMING };

constexpr int INPUT_CAP = 1500;
constexpr int HEADER_H = 54;

// menu and model list geometry (shared by app.cpp and ui.cpp)
constexpr int MENU_ITEMS = 8, MENU_TOP = 112, MENU_ROW = 48;
constexpr int MODEL_TOP = 64, MODEL_ROW = 48, MODEL_ROWS = 8, BUTTON_Y = 466;

// Models offered by the laptop bridge (kept on the heap: the app image must stay under 64 KB).
constexpr int MAX_MODELS = 32;
struct ModelList {
    uint8_t total, got;
    int8_t cur;          // index of the model in use, -1 unknown
    bool loading;
    char id[MAX_MODELS][40];
    char name[MAX_MODELS][28];
};
extern ModelList *models;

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
    int modelSel, modelTop;  // model screen: highlighted row, first visible row
};

extern State s;
extern Layout L;

void init();
void release();
void computeLayout();
void openModels();
void chooseModel(int i);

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
