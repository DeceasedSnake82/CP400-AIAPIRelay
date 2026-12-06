#include "app.h"

#include <sdk/os/input.h>

#include "chat.h"
#include "font.h"
#include "gfx.h"
#include "link.h"
#include "mem.h"
#include "proto.h"

namespace app {

State s;
Layout L;

// ---------------------------------------------------------------- output queue

static uint8_t outq[2048];
static int outHead = 0, outLen = 0;

static bool queueFrame(uint8_t type, const uint8_t *payload, int len) {
    uint8_t buf[proto::MAX_PAYLOAD + 5];
    int n = proto::encode(type, payload, len, buf);
    if (outLen + n > (int)sizeof(outq)) return false;
    for (int i = 0; i < n; ++i) outq[(outHead + outLen + i) % sizeof(outq)] = buf[i];
    outLen += n;
    ++s.framesOut;
    return true;
}

static bool queueFrame(uint8_t type) { return queueFrame(type, nullptr, 0); }

static void flushOut() {
    if (lnk::state != lnk::OPEN) { outLen = 0; return; }
    for (int guard = 0; guard < 8 && outLen > 0; ++guard) {
        uint8_t tmp[256];
        int n = outLen < (int)sizeof(tmp) ? outLen : (int)sizeof(tmp);
        for (int i = 0; i < n; ++i) tmp[i] = outq[(outHead + i) % sizeof(outq)];
        int w = lnk::write(tmp, n);
        if (w <= 0) break;
        outHead = (outHead + w) % sizeof(outq);
        outLen -= w;
    }
}

// ---------------------------------------------------------------- helpers

static void copyStr(char *dst, int cap, const char *src, int len = -1) {
    int i = 0;
    while (i < cap - 1 && (len < 0 ? src[i] != 0 : i < len)) { dst[i] = src[i]; ++i; }
    dst[i] = 0;
}

void toast(const char *msg) {
    copyStr(s.toast, sizeof(s.toast), msg);
    s.toastUntil = s.now + 2500;
    s.dirty = true;
}

static void markChatChanged() { s.dirty = true; }

// ---------------------------------------------------------------- init / layout

ModelList *models = nullptr;

void init() {
    if (!models) models = (ModelList *)memAlloc(sizeof(ModelList));
    if (models) { models->total = models->got = 0; models->cur = -1; models->loading = false; }
    s = State{};
    s.kbVisible = true;
    s.touchKey = -1;
    s.flashKey = -1;
    s.replyMsg = -1;
    s.dirty = true;
    copyStr(s.model, sizeof(s.model), "");
    chat::clear();
    kb::layer = kb::LETTERS;
    kb::shift = 1;
    computeLayout();
}

void release() {
    memFree(models);
    models = nullptr;
}

void computeLayout() {
    L.kbTop = s.kbVisible ? gfx::H - kb::HEIGHT : gfx::H;
    // input box: text width = 320 - 2*10 (margin) - 16 (left pad) - 44 (send button)
    const int textW = 320 - 20 - 16 - 44;
    int lines = chat::countLines(font_body, s.input, s.inputLen, textW);
    if (lines > 4) lines = 4;
    L.inputLines = lines;
    L.inputH = 24 + lines * font_body.lineHeight;
    if (L.inputH < 46) L.inputH = 46;
    L.inputTop = L.kbTop - L.inputH - 8;
    L.chatTop = HEADER_H;
    L.chatBottom = L.inputTop - 6;
    L.nKeys = s.kbVisible ? kb::layout(L.kbTop, L.keys) : 0;
}

// ---------------------------------------------------------------- input editing

static void insertChar(uint8_t c) {
    if (s.inputLen >= INPUT_CAP) { toast("Message is too long"); return; }
    s.input[s.inputLen++] = (char)c;
    s.input[s.inputLen] = 0;
    if (kb::shift == 1 && kb::layer == kb::LETTERS && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')))
        kb::shift = 0;
    if (c == ' ' && kb::layer == kb::NUMBERS) kb::layer = kb::LETTERS;  // like phone keyboards
    // auto-capitalise after ". " / "? " / "! "
    if (c == ' ' && kb::shift == 0 && s.inputLen >= 2) {
        char p = s.input[s.inputLen - 2];
        if (p == '.' || p == '?' || p == '!') kb::shift = 1;
    }
    s.dirty = true;
}

static void backspace() {
    if (s.inputLen > 0) {
        s.input[--s.inputLen] = 0;
        if (s.inputLen == 0) kb::shift = 1;
        s.dirty = true;
    }
}

void newChat() {
    if (s.reply != R_IDLE) cancelReply(nullptr);
    chat::clear();
    s.scroll = 0;
    s.replyMsg = -1;
    s.status[0] = 0;
    queueFrame(proto::C_NEW);
    s.screen = CHAT;
    s.dirty = true;
}

void sendInput() {
    // trim
    int a = 0, b = s.inputLen;
    while (a < b && (s.input[a] == ' ' || s.input[a] == '\n')) ++a;
    while (b > a && (s.input[b - 1] == ' ' || s.input[b - 1] == '\n')) --b;
    if (a == b) return;
    if (s.reply != R_IDLE) { toast("Wait for the answer (Clear stops it)"); return; }
    if (lnk::state != lnk::OPEN || !s.connected) {
        toast(lnk::state == lnk::OPEN ? "Laptop bridge not answering" : "Not connected - tap the status");
        return;
    }
    chat::add(chat::USER, s.input + a, b - a);
    for (int i = a; i < b; i += 200) {
        int n = b - i < 200 ? b - i : 200;
        queueFrame(proto::C_TEXT, reinterpret_cast<const uint8_t *>(s.input + i), n);
    }
    queueFrame(proto::C_SEND);
    s.replyMsg = chat::add(chat::ASSISTANT, "", 0);
    s.reply = R_WAITING;
    s.status[0] = 0;
    s.inputLen = 0;
    s.input[0] = 0;
    s.scroll = 0;
    kb::shift = 1;
    if (kb::layer != kb::LETTERS) kb::layer = kb::LETTERS;
    s.dirty = true;
}

static void finishReply(const char *note) {
    if (s.replyMsg >= 0 && s.replyMsg < chat::count) {
        chat::Msg &m = chat::msgs[s.replyMsg];
        m.done = true;
        if (m.len == 0 && s.replyMsg == chat::count - 1) --chat::count;  // drop empty bubble
    }
    if (note && note[0]) {
        int n = 0;
        while (note[n]) ++n;
        chat::add(chat::NOTE, note, n);
    }
    s.reply = R_IDLE;
    s.replyMsg = -1;
    s.status[0] = 0;
    s.dirty = true;
}

void cancelReply(const char *why) {
    if (s.reply == R_IDLE) return;
    queueFrame(proto::C_CANCEL);
    finishReply(why);
}

// ---------------------------------------------------------------- keys

static uint8_t keyChar(uint16_t code) {
    if (code >= KEYCODE_0 && code <= KEYCODE_9) return (uint8_t)code;
    switch (code) {
    case KEYCODE_DOT: return '.';
    case KEYCODE_COMMA: return ',';
    case KEYCODE_PLUS: return '+';
    case KEYCODE_MINUS: return '-';
    case KEYCODE_NEGATIVE: return '-';
    case KEYCODE_TIMES: return '*';
    case KEYCODE_DIVIDE: return '/';
    case KEYCODE_OPEN_PARENTHESIS: return '(';
    case KEYCODE_CLOSE_PARENTHESIS: return ')';
    case KEYCODE_EQUALS: return '=';
    case KEYCODE_POWER: return '^';
    case KEYCODE_X: return 'x';
    case KEYCODE_Y: return 'y';
    case KEYCODE_Z: return 'z';
    case KEYCODE_EXP: return 'e';
    default: return 0;
    }
}

// ---------------------------------------------------------------- model choice

void openModels() {
    s.screen = MODELS;
    s.modelTop = 0;
    s.modelSel = 0;
    if (!models) return;
    if (s.connected && lnk::state == lnk::OPEN) {
        models->total = models->got = 0;
        models->cur = -1;
        models->loading = true;
        queueFrame(proto::C_MODELS);
    }
}

static void showModelRow(int i) {
    if (i < s.modelTop) s.modelTop = i;
    if (i >= s.modelTop + MODEL_ROWS) s.modelTop = i - MODEL_ROWS + 1;
}

void chooseModel(int i) {
    if (!models || i < 0 || i >= models->got) return;
    int n = 0;
    while (n < (int)sizeof(models->id[0]) && models->id[i][n]) ++n;
    if (!s.connected || !queueFrame(proto::C_MODEL, reinterpret_cast<const uint8_t *>(models->id[i]), n)) {
        toast("Not connected to the laptop");
        return;
    }
    models->cur = (int8_t)i;
    char t[64];
    copyStr(t, sizeof(t), "Model: ");
    int k = 0;
    while (t[k]) ++k;
    copyStr(t + k, sizeof(t) - k, models->name[i]);
    toast(t);
    s.screen = CHAT;
}

static void menuActivate(int i) {
    switch (i) {
    case 0: newChat(); break;
    case 1: openModels(); break;
    case 2: {
        lnk::Kind k = lnk::kind == lnk::USB ? lnk::SERIAL : lnk::USB;
        lnk::close();
        lnk::kind = k;
        s.connected = false;
        s.wantConnect = true;
        s.screen = CHAT;
        break;
    }
    case 3: s.wantConnect = true; s.screen = CHAT; break;
    case 4: s.screen = DIAG; break;
    case 5: s.screen = HELP; break;
    case 6: s.wantQuit = true; break;
    default: s.screen = CHAT; break;
    }
    s.dirty = true;
}

void onKey(uint16_t code) {
    s.dirty = true;
    if (code == KEYCODE_POWER_CLEAR) {
        if (s.screen != CHAT) { s.screen = CHAT; return; }
        if (s.reply != R_IDLE) { cancelReply("Stopped"); return; }
        if (s.quitArmed && s.now - s.quitArmedAt < 2500) { s.wantQuit = true; return; }
        s.quitArmed = true;
        s.quitArmedAt = s.now;
        toast("Press Clear again to exit");
        return;
    }
    if (s.screen == MENU) {
        if (code == KEYCODE_UP) s.menuSel = (s.menuSel + MENU_ITEMS - 1) % MENU_ITEMS;
        else if (code == KEYCODE_DOWN) s.menuSel = (s.menuSel + 1) % MENU_ITEMS;
        else if (code == KEYCODE_EXE) menuActivate(s.menuSel);
        return;
    }
    if (s.screen == MODELS) {
        int n = models ? models->got : 0;
        if (code == KEYCODE_UP && n) s.modelSel = (s.modelSel + n - 1) % n;
        else if (code == KEYCODE_DOWN && n) s.modelSel = (s.modelSel + 1) % n;
        else if (code == KEYCODE_EXE && n) { chooseModel(s.modelSel); return; }
        else if (code == KEYCODE_BACKSPACE) { s.screen = CHAT; return; }
        showModelRow(s.modelSel);
        return;
    }
    if (s.screen != CHAT) {
        if (code == KEYCODE_EXE || code == KEYCODE_BACKSPACE) s.screen = CHAT;
        else if (s.screen == DIAG && code == KEYCODE_0) queueFrame(proto::C_PING);
        return;
    }
    switch (code) {
    case KEYCODE_EXE: sendInput(); return;
    case KEYCODE_BACKSPACE: backspace(); return;
    case KEYCODE_KEYBOARD: s.kbVisible = !s.kbVisible; return;
    case KEYCODE_SHIFT: kb::shift = kb::shift ? 0 : 1; return;
    case KEYCODE_UP: s.scroll += 60; return;
    case KEYCODE_DOWN: s.scroll -= 60; if (s.scroll < 0) s.scroll = 0; return;
    case KEYCODE_LEFT: s.scroll += 240; return;
    case KEYCODE_RIGHT: s.scroll = 0; return;
    default: break;
    }
    uint8_t c = keyChar(code);
    if (c) insertChar(c);
}

// ---------------------------------------------------------------- touch

static void keyAction(int idx) {
    const kb::Key &k = L.keys[idx];
    s.flashKey = idx;
    s.flashUntil = s.now + 120;
    switch (k.action) {
    case kb::CHAR: insertChar(kb::charFor(k)); break;
    case kb::SPACE: insertChar(' '); break;
    case kb::BACKSPACE: backspace(); break;
    case kb::SHIFT: {
        // tap: toggle one-shot, double tap within 350 ms: caps lock
        static uint32_t lastShiftTap = 0;
        if (kb::shift == 1 && s.now - lastShiftTap < 350) kb::shift = 2;
        else kb::shift = kb::shift ? 0 : 1;
        lastShiftTap = s.now;
        break;
    }
    case kb::LAYER: kb::layer = (kb::Layer)k.value; break;
    case kb::SEND: sendInput(); break;
    default: break;
    }
    s.dirty = true;
}

// header / menu geometry (shared with ui.cpp through these constants)
static bool inRect(int x, int y, int rx, int ry, int rw, int rh) {
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

void onTouch(int dir, int x, int y) {
    if (x < 0 || y < 0 || x >= gfx::W || y >= gfx::H) {
        if (dir == TOUCH_UP) { s.touching = false; s.touchKey = -1; }
        return;
    }
    s.dirty = true;
    if (s.screen == MENU) {
        if (dir != TOUCH_UP) return;
        if (y >= MENU_TOP && y < MENU_TOP + MENU_ITEMS * MENU_ROW) menuActivate((y - MENU_TOP) / MENU_ROW);
        else if (y < HEADER_H) s.screen = CHAT;
        return;
    }
    if (s.screen == MODELS) {
        if (dir != TOUCH_UP) return;
        int n = models ? models->got : 0;
        if (y >= BUTTON_Y - 6) {
            if (x < 160) s.screen = CHAT;
            else if (n > MODEL_ROWS) {  // next page, wrapping to the top
                s.modelTop = s.modelTop + MODEL_ROWS >= n ? 0 : s.modelTop + MODEL_ROWS;
                s.modelSel = s.modelTop;
            } else if (!models || !models->loading) openModels();  // refresh
        } else if (y >= MODEL_TOP && y < MODEL_TOP + MODEL_ROWS * MODEL_ROW) {
            int i = s.modelTop + (y - MODEL_TOP) / MODEL_ROW;
            if (i < n) chooseModel(i);
        } else if (y < HEADER_H) {
            s.screen = CHAT;
        }
        return;
    }
    if (s.screen == DIAG || s.screen == HELP) {
        if (dir != TOUCH_UP) return;
        // bottom buttons (ui.cpp): Back at x<160, action at x>=160, y >= 460
        if (y >= 460) {
            if (s.screen == DIAG && x >= 160) queueFrame(proto::C_PING);
            else if (s.screen == DIAG && x < 160) s.screen = CHAT;
            else s.screen = CHAT;
        }
        return;
    }

    if (dir == TOUCH_DOWN) {
        s.touching = true;
        s.touchStartX = x;
        s.touchStartY = s.touchLastY = y;
        s.dragged = false;
        s.touchDownAt = s.lastRepeat = s.now;
        s.touchKey = -1;
        s.touchInChat = false;
        if (y >= L.kbTop && s.kbVisible) {
            s.touchKey = kb::hit(L.keys, L.nKeys, x, y);
            if (s.touchKey >= 0) keyAction(s.touchKey);
        } else if (y >= L.chatTop && y < L.chatBottom) {
            s.touchInChat = true;
        }
        return;
    }
    if (dir == TOUCH_HOLD_DRAG) {
        if (!s.touching) return;
        if (s.touchKey >= 0 && L.keys[s.touchKey].action == kb::BACKSPACE) {
            if (s.now - s.touchDownAt > 450 && s.now - s.lastRepeat > 60) {
                backspace();
                s.lastRepeat = s.now;
            }
            return;
        }
        if (s.touchInChat) {
            int dy = y - s.touchLastY;
            if (dy > 3 || dy < -3 || s.dragged) {
                int t = s.touchStartY - y;
                if (t > 6 || t < -6) s.dragged = true;
                s.scroll += dy;
                if (s.scroll < 0) s.scroll = 0;
                s.touchLastY = y;
            }
        }
        return;
    }
    if (dir == TOUCH_UP) {
        bool tap = s.touching && !s.dragged;
        s.touching = false;
        s.touchKey = -1;
        if (!tap) return;
        int sx = s.touchStartX, sy = s.touchStartY;
        if (sy < HEADER_H) {
            if (inRect(sx, sy, 0, 0, 56, HEADER_H)) { s.screen = MENU; s.menuSel = 0; }
            else if (inRect(sx, sy, 264, 0, 56, HEADER_H)) newChat();
            else if (lnk::state != lnk::OPEN) s.wantConnect = true;  // tap the status line to reconnect
            return;
        }
        if (sy >= L.inputTop && sy < L.inputTop + L.inputH) {
            if (sx >= 320 - 10 - 44) sendInput();
            else if (!s.kbVisible) s.kbVisible = true;
            return;
        }
        if (s.touchInChat && lnk::state != lnk::OPEN && chat::count == 0) s.wantConnect = true;
    }
}

// ---------------------------------------------------------------- time

bool tick(uint32_t dt) {
    s.now += dt;
    bool anim = false;

    // reveal streamed text smoothly
    for (int i = chat::count - 1; i >= 0 && i >= chat::count - 3; --i) {
        chat::Msg &m = chat::msgs[i];
        if (m.shown < m.len) {
            uint32_t backlog = m.len - m.shown;
            uint32_t step = 1 + backlog / 10 + dt / 14;
            if (step > backlog) step = backlog;
            m.shown += step;
            s.dirty = true;
            anim = true;
        }
    }
    if (s.reply == R_WAITING) anim = true;  // typing dots
    if (s.toastUntil && s.now >= s.toastUntil) { s.toastUntil = 0; s.dirty = true; }
    if (s.quitArmed && s.now - s.quitArmedAt > 2500) s.quitArmed = false;
    if (s.flashKey >= 0 && s.now >= s.flashUntil) { s.flashKey = -1; s.dirty = true; }
    if (s.touching && s.touchKey >= 0) anim = true;

    // connection health
    bool was = s.connected;
    s.connected = lnk::state == lnk::OPEN && s.lastRx != 0 && s.now - s.lastRx < 5000;
    if (was != s.connected) s.dirty = true;
    if (lnk::state == lnk::OPEN) {
        if (!s.connected && s.now - s.lastHelloSent > 1500) {
            // last byte: 1 if the calculator still shows a conversation (bridge keeps its history)
            uint8_t hello[8] = {'C', 'P', 'C', 'H', 'A', 'T', (uint8_t)proto::VERSION, (uint8_t)(chat::count > 0)};
            queueFrame(proto::C_HELLO, hello, 8);
            s.lastHelloSent = s.now;
        } else if (s.connected && s.now - s.lastPingSent > 1500) {
            queueFrame(proto::C_PING);
            s.lastPingSent = s.now;
        }
    }
    if (s.reply != R_IDLE && !s.connected && s.lastRx && s.now - s.lastRx > 15000)
        finishReply("Connection lost");
    if (s.screen == DIAG) anim = true;
    return anim;
}

// ---------------------------------------------------------------- frames

static void handleFrame(const proto::Frame &f) {
    s.lastRx = s.now;
    ++s.framesIn;
    switch (f.type) {
    case proto::L_HELLO:
        copyStr(s.model, sizeof(s.model), reinterpret_cast<const char *>(f.data), f.len);
        s.dirty = true;
        break;
    case proto::L_MODEL:
        if (models && f.len >= 4 && f.data[0] < MAX_MODELS) {
            int i = f.data[0];
            models->total = f.data[1] < MAX_MODELS ? f.data[1] : MAX_MODELS;
            const char *p = reinterpret_cast<const char *>(f.data + 3);
            int idLen = 0;
            while (3 + idLen < f.len && p[idLen]) ++idLen;
            copyStr(models->id[i], sizeof(models->id[i]), p, idLen);
            int nameAt = 3 + idLen + 1;
            if (nameAt < f.len)
                copyStr(models->name[i], sizeof(models->name[i]), p + idLen + 1, f.len - nameAt);
            else
                copyStr(models->name[i], sizeof(models->name[i]), models->id[i]);
            if (i + 1 > models->got) models->got = (uint8_t)(i + 1);
            if (f.data[2] & 1) {
                models->cur = (int8_t)i;
                s.modelSel = i;
                showModelRow(i);
            }
            if (models->got >= models->total) models->loading = false;
            s.dirty = true;
        }
        break;
    case proto::L_PONG:
        break;
    case proto::L_STATUS:
        copyStr(s.status, sizeof(s.status), reinterpret_cast<const char *>(f.data), f.len);
        s.dirty = true;
        break;
    case proto::L_TEXT:
        if (s.reply != R_IDLE && s.replyMsg >= 0 && s.replyMsg < chat::count) {
            chat::append(s.replyMsg, reinterpret_cast<const char *>(f.data), f.len);
            // chat::append may have dropped old messages; the reply is always the last one
            s.replyMsg = chat::count - 1;
            s.reply = R_STREAMING;
            s.status[0] = 0;
            markChatChanged();
        }
        s.ackPending += f.len;
        break;
    case proto::L_END:
        if (s.reply != R_IDLE) finishReply(reinterpret_cast<const char *>(f.data));
        break;
    case proto::L_ERROR:
        if (s.reply != R_IDLE) finishReply(reinterpret_cast<const char *>(f.data));
        else chat::add(chat::NOTE, reinterpret_cast<const char *>(f.data), f.len);
        s.dirty = true;
        break;
    default:
        break;
    }
}

static proto::Decoder decoder;
static proto::Frame frame;

void onLinkOpened() {
    decoder = proto::Decoder();
    outHead = outLen = 0;
    s.lastRx = 0;
    s.lastHelloSent = 0;
    s.connected = false;
    s.dirty = true;
}

void pumpLink() {
    if (lnk::state != lnk::OPEN) return;
    uint8_t buf[512];
    for (int guard = 0; guard < 8; ++guard) {
        int n = lnk::read(buf, sizeof(buf));
        if (n <= 0) break;
        for (int i = 0; i < n; ++i)
            if (decoder.feed(buf[i], frame)) handleFrame(frame);
    }
    if (s.ackPending) {
        uint32_t a = s.ackPending > 65535 ? 65535 : s.ackPending;
        uint8_t p[2] = {(uint8_t)(a >> 8), (uint8_t)a};
        if (queueFrame(proto::C_ACK, p, 2)) s.ackPending -= a;
    }
    flushOut();
}

}  // namespace app
