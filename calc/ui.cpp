#include "ui.h"

#include "app.h"
#include "chat.h"
#include "gfx.h"
#include "keyboard.h"
#include "link.h"
#include "osfix.h"

using namespace gfx;

namespace ui {

// palette (warm, Claude-like)
static constexpr uint16_t BG = rgb(250, 249, 245);
static constexpr uint16_t INK = rgb(31, 30, 29);
static constexpr uint16_t MUTED = rgb(135, 132, 124);
static constexpr uint16_t LINE = rgb(229, 226, 217);
static constexpr uint16_t BUBBLE = rgb(237, 233, 222);
static constexpr uint16_t ACCENT = rgb(217, 119, 87);
static constexpr uint16_t ACCENT_DARK = rgb(189, 93, 64);
static constexpr uint16_t KB_BG = rgb(226, 223, 214);
static constexpr uint16_t KEY = rgb(255, 255, 255);
static constexpr uint16_t KEY_SPECIAL = rgb(205, 201, 190);
static constexpr uint16_t KEY_SHADOW = rgb(180, 176, 166);
static constexpr uint16_t KEY_PRESSED = rgb(190, 186, 176);
static constexpr uint16_t GREEN = rgb(64, 160, 90);
static constexpr uint16_t RED = rgb(200, 70, 60);
static constexpr uint16_t AMBER = rgb(215, 160, 40);
static constexpr uint16_t WHITE = rgb(255, 255, 255);
static constexpr uint16_t INPUT_BG = rgb(255, 255, 255);
static constexpr uint16_t INPUT_BORDER = rgb(214, 210, 199);

// geometry of message layout
static constexpr int MARGIN = 14;
static constexpr int ASSIST_X = 38;                     // text start for assistant messages
static constexpr int ASSIST_W = 320 - ASSIST_X - MARGIN;
static constexpr int USER_MAXW = 224;                   // max text width in a user bubble
static constexpr int BUBBLE_PX = 12, BUBBLE_PY = 8;
static constexpr int NOTE_W = 260;
static constexpr int GAP = 16;

// 12 directions for the "burst" logo, scaled by 64
static const int8_t DIRX[12] = {64, 55, 32, 0, -32, -55, -64, -55, -32, 0, 32, 55};
static const int8_t DIRY[12] = {0, 32, 55, 64, 55, 32, 0, -32, -55, -64, -55, -32};

static void burst(int cx, int cy, int r, int t, uint16_t c) {
    for (int i = 0; i < 12; ++i) {
        int len = (i & 1) ? r * 3 / 4 : r;
        thickLine(cx, cy, cx + DIRX[i] * len / 64, cy + DIRY[i] * len / 64, t, c);
    }
    disc(cx, cy, t, c);
}

// ------------------------------------------------------------ message layout

static int msgHeight(chat::Msg &m) {
    int shown = (int)m.shown;
    if (m.height >= 0 && m.hShown == shown) return m.height;
    const char *t = chat::textOf(m);
    int h;
    if (m.role == chat::USER) {
        h = chat::countLines(font_body, t, shown, USER_MAXW) * font_body.lineHeight + 2 * BUBBLE_PY;
    } else if (m.role == chat::ASSISTANT) {
        h = shown == 0 ? font_body.lineHeight : chat::countLines(font_body, t, shown, ASSIST_W) * font_body.lineHeight;
    } else {
        h = chat::countLines(font_small, t, shown, NOTE_W) * font_small.lineHeight;
    }
    m.height = h;
    m.hShown = shown;
    return h;
}

static void drawLines(const Font &f, const char *t, int len, int x, int y, int maxW, uint16_t c, int clipTop, int clipBot,
                      bool center = false) {
    int pos = 0, end;
    while (pos < len) {
        int start = pos;
        pos = chat::wrapLine(f, t, len, pos, maxW, end);
        if (y + f.lineHeight > clipTop && y < clipBot) {
            int lx = x;
            if (center) lx = x + (maxW - textWidth(f, t + start, end - start)) / 2;
            text(f, lx, y, t + start, end - start, c);
        }
        y += f.lineHeight;
    }
}

static void typingDots(int x, int y) {
    int phase = (int)((app::s.now / 160) % 6);
    for (int i = 0; i < 3; ++i) {
        int k = phase - i;
        bool on = k >= 0 && k < 3;
        disc(x + i * 12, y, on ? 4 : 3, on ? MUTED : LINE);
    }
}

static void drawChat() {
    const int top = app::L.chatTop, bot = app::L.chatBottom;
    const int viewH = bot - top;

    int total = 12;
    for (int i = 0; i < chat::count; ++i) total += msgHeight(chat::msgs[i]) + GAP;
    // keep the reading position when content grows above a scrolled view
    if (app::s.scroll > 0 && app::s.contentH && total > app::s.contentH) app::s.scroll += total - app::s.contentH;
    app::s.contentH = total;
    int maxScroll = total - viewH;
    if (maxScroll < 0) maxScroll = 0;
    if (app::s.scroll > maxScroll) app::s.scroll = maxScroll;
    if (app::s.scroll < 0) app::s.scroll = 0;

    setClip(0, top, W, bot);
    if (chat::count == 0) {
        int cy = top + viewH / 2 - 40;
        if (cy < top + 40) cy = top + 40;
        burst(160, cy, 26, 5, ACCENT);
        textCentered(font_title, 160, cy + 40, "How can I help?", INK);
        const char *hint;
        if (!app::s.connected)
            hint = lnk::state == lnk::OPEN ? "Waiting for the laptop bridge..." : "Not connected - tap here to connect";
        else
            hint = "Type below. EXE or the arrow sends.";
        textCentered(font_small, 160, cy + 76, hint, MUTED);
        resetClip();
        return;
    }

    // y of the first message so the newest content sits at the bottom
    int y = (total <= viewH) ? top + 12 : bot - total + app::s.scroll + 12;
    for (int i = 0; i < chat::count; ++i) {
        chat::Msg &m = chat::msgs[i];
        int h = msgHeight(m);
        if (y + h >= top && y < bot) {
            const char *t = chat::textOf(m);
            int shown = (int)m.shown;
            if (m.role == chat::USER) {
                int tw = chat::maxLineWidth(font_body, t, shown, USER_MAXW);
                int bw = tw + 2 * BUBBLE_PX;
                int bx = W - MARGIN - bw;
                roundRect(bx, y, bw, h, 16, BUBBLE);
                drawLines(font_body, t, shown, bx + BUBBLE_PX, y + BUBBLE_PY, USER_MAXW, INK, top, bot);
            } else if (m.role == chat::ASSISTANT) {
                burst(MARGIN + 9, y + 9, 8, 2, ACCENT);
                if (shown == 0) typingDots(ASSIST_X + 6, y + 10);
                else drawLines(font_body, t, shown, ASSIST_X, y, ASSIST_W, INK, top, bot);
            } else {
                drawLines(font_small, t, shown, (W - NOTE_W) / 2, y, NOTE_W, MUTED, top, bot, true);
            }
        }
        y += h + GAP;
    }
    // status line under a pending answer ("thinking", "searching the web")
    resetClip();
    if (app::s.status[0] && app::s.reply != app::R_IDLE) {
        int w = textWidth(font_small, app::s.status) + 20;
        roundRect(160 - w / 2, bot - 22, w, 20, 10, BUBBLE);
        textCentered(font_small, 160, bot - 20, app::s.status, MUTED);
    }
    // scroll hint
    if (app::s.scroll > 0) {
        roundRect(160 - 18, bot - 30, 36, 24, 12, INK);
        thickLine(160 - 6, bot - 21, 160, bot - 15, 2, WHITE);
        thickLine(160 + 6, bot - 21, 160, bot - 15, 2, WHITE);
    }
}

// ------------------------------------------------------------ header

static void drawHeader() {
    fill(0, 0, W, app::HEADER_H, BG);
    hline(0, app::HEADER_H - 1, W, LINE);
    // menu icon
    for (int i = 0; i < 3; ++i) roundRect(18, 17 + i * 8, 22, 3, 1, INK);
    // new chat icon: rounded square with a plus
    roundRect(276, 14, 28, 28, 8, INK);
    roundRect(278, 16, 24, 24, 6, BG);
    fill(289, 21, 2, 14, INK);
    fill(283, 27, 14, 2, INK);

    textCentered(font_title, 160, 2, "Claude", INK);
    // status line
    char line[80];
    int n = 0;
    uint16_t dot;
    const char *stateTxt;
    if (lnk::state == lnk::UNSUPPORTED) { dot = RED; stateTxt = "no USB support"; }
    else if (lnk::state != lnk::OPEN) { dot = RED; stateTxt = "offline - tap to connect"; }
    else if (!app::s.connected) { dot = AMBER; stateTxt = "waiting for laptop"; }
    else { dot = GREEN; stateTxt = nullptr; }
    if (stateTxt) {
        for (const char *p = stateTxt; *p && n < 70; ++p) line[n++] = *p;
    } else {
        const char *m = app::s.model[0] ? app::s.model : "connected";
        for (const char *p = m; *p && n < 50; ++p) line[n++] = *p;
        const char *k = lnk::kindName(lnk::kind);
        line[n++] = ' '; line[n++] = (char)0x89; line[n++] = ' ';  // bullet
        for (const char *p = k; *p && n < 70; ++p) line[n++] = *p;
    }
    line[n] = 0;
    int w = textWidth(font_small, line) + 12;
    int x = 160 - w / 2;
    disc(x + 3, 38, 3, dot);
    text(font_small, x + 12, 31, line, MUTED);
}

// ------------------------------------------------------------ input bar

static void drawInput() {
    const int x = 10, y = app::L.inputTop, w = W - 20, h = app::L.inputH;
    fill(0, y - 6, W, app::L.kbTop - (y - 6), BG);
    roundRect(x, y, w, h, 22, INPUT_BORDER);
    roundRect(x + 1, y + 1, w - 2, h - 2, 21, INPUT_BG);

    const int tx = x + 16, tw = w - 16 - 44;
    const int lines = app::L.inputLines;
    int ty = y + 12;
    if (app::s.inputLen == 0) {
        text(font_body, tx, ty, "Message Claude", MUTED);
        if ((app::s.now / 530) % 2 == 0) fill(tx - 1, ty + 1, 2, font_body.lineHeight - 2, ACCENT);
    } else {
        // show the last `lines` lines of the input
        int total = chat::countLines(font_body, app::s.input, app::s.inputLen, tw);
        int skip = total - lines;
        int pos = 0, end = 0, li = 0, cx = tx, cy = ty;
        const char *t = app::s.input;
        const int len = app::s.inputLen;
        while (pos < len) {
            int start = pos;
            pos = chat::wrapLine(font_body, t, len, pos, tw, end);
            if (li >= skip) {
                cx = text(font_body, tx, ty, t + start, end - start, INK);
                cy = ty;
                ty += font_body.lineHeight;
            }
            ++li;
        }
        if (len > 0 && t[len - 1] == '\n') { cx = tx; cy = ty; }
        if ((app::s.now / 530) % 2 == 0) fill(cx + 1, cy + 1, 2, font_body.lineHeight - 2, ACCENT);
    }
    // send / stop button
    int bx = x + w - 40, by = y + h - 40;
    bool busy = app::s.reply != app::R_IDLE;
    bool can = app::s.inputLen > 0 && app::s.connected;
    disc(bx + 16, by + 16, 16, busy ? INK : (can ? ACCENT : LINE));
    if (busy) {
        fill(bx + 11, by + 11, 10, 10, WHITE);
    } else {
        thickLine(bx + 16, by + 24, bx + 16, by + 9, 3, WHITE);
        thickLine(bx + 10, by + 15, bx + 16, by + 9, 3, WHITE);
        thickLine(bx + 22, by + 15, bx + 16, by + 9, 3, WHITE);
    }
}

// ------------------------------------------------------------ keyboard

static void drawKeyboard() {
    if (!app::s.kbVisible) return;
    fill(0, app::L.kbTop, W, H - app::L.kbTop, KB_BG);
    for (int i = 0; i < app::L.nKeys; ++i) {
        const kb::Key &k = app::L.keys[i];
        bool special = k.action != kb::CHAR && k.action != kb::SPACE;
        bool pressed = (i == app::s.flashKey) || (app::s.touching && i == app::s.touchKey);
        uint16_t face = pressed ? KEY_PRESSED : (special ? KEY_SPECIAL : KEY);
        if (k.action == kb::SEND) face = pressed ? ACCENT_DARK : ACCENT;
        if (k.action == kb::SHIFT && kb::shift) face = kb::shift == 2 ? ACCENT : WHITE;
        roundRect(k.x, k.y + 1, k.w, k.h, 7, KEY_SHADOW);
        roundRect(k.x, k.y, k.w, k.h, 7, face);
        int cx = k.x + k.w / 2, cy = k.y + k.h / 2;
        switch (k.action) {
        case kb::CHAR: {
            char c = (char)kb::charFor(k);
            int cw = charWidth(font_key, (uint8_t)c);
            text(font_key, cx - cw / 2, cy - font_key.lineHeight / 2, &c, 1, INK);
            break;
        }
        case kb::SHIFT: {
            uint16_t c = kb::shift == 2 ? WHITE : INK;
            thickLine(cx, cy - 9, cx - 8, cy, 2, c);
            thickLine(cx, cy - 9, cx + 8, cy, 2, c);
            fill(cx - 8, cy, 5, 2, c);
            fill(cx + 4, cy, 5, 2, c);
            fill(cx - 4, cy, 2, 8, c);
            fill(cx + 3, cy, 2, 8, c);
            fill(cx - 4, cy + 7, 9, 2, c);
            break;
        }
        case kb::BACKSPACE: {
            thickLine(cx - 10, cy, cx - 4, cy - 7, 2, INK);
            thickLine(cx - 10, cy, cx - 4, cy + 7, 2, INK);
            hline(cx - 4, cy - 7, 14, INK); hline(cx - 4, cy - 8, 14, INK);
            hline(cx - 4, cy + 7, 14, INK); hline(cx - 4, cy + 6, 14, INK);
            vline(cx + 9, cy - 8, 16, INK); vline(cx + 10, cy - 8, 16, INK);
            thickLine(cx - 1, cy - 3, cx + 5, cy + 3, 2, INK);
            thickLine(cx + 5, cy - 3, cx - 1, cy + 3, 2, INK);
            break;
        }
        case kb::SEND:
            thickLine(cx, cy + 8, cx, cy - 8, 3, WHITE);
            thickLine(cx - 7, cy - 1, cx, cy - 8, 3, WHITE);
            thickLine(cx + 7, cy - 1, cx, cy - 8, 3, WHITE);
            break;
        default:
            if (k.label) {
                const Font &f = font_small;
                textCentered(f, cx, cy - f.lineHeight / 2, k.label, INK);
            }
            break;
        }
    }
}

// ------------------------------------------------------------ other screens

static void drawTitleBar(const char *title) {
    fill(0, 0, W, app::HEADER_H, BG);
    hline(0, app::HEADER_H - 1, W, LINE);
    textCentered(font_title, 160, 12, title, INK);
}

static void drawButton(int x, int y, int w, int h, const char *label, bool primary) {
    roundRect(x, y, w, h, h / 2, primary ? ACCENT : BUBBLE);
    textCentered(font_bold, x + w / 2, y + (h - font_bold.lineHeight) / 2, label, primary ? WHITE : INK);
}

static void joinStr(char *out, int cap, const char *a, const char *b) {
    int n = 0;
    for (const char *p = a; *p && n < cap - 1; ++p) out[n++] = *p;
    for (const char *p = b; *p && n < cap - 1; ++p) out[n++] = *p;
    out[n] = 0;
}

static void drawMenu() {
    clear(BG);
    drawTitleBar("Menu");
    char model[64], conn[40];
    joinStr(model, sizeof(model), "Model: ", app::s.model[0] ? app::s.model : "choose");
    joinStr(conn, sizeof(conn), "Connection: ", lnk::kindName(lnk::kind));
    const char *items[app::MENU_ITEMS] = {"New chat", model, conn, "Reconnect",
                                          "Link diagnostics", "Keys & help", "Exit", "Back"};
    text(font_small, 24, 84, "Tap an item, or use the arrows and EXE", MUTED);
    for (int i = 0; i < app::MENU_ITEMS; ++i) {
        int y = app::MENU_TOP + i * app::MENU_ROW;
        if (i == app::s.menuSel) roundRect(12, y + 2, W - 24, app::MENU_ROW - 4, 14, BUBBLE);
        text(font_body, 28, y + (app::MENU_ROW - font_body.lineHeight) / 2, items[i], i == 6 ? RED : INK);
        hline(24, y + app::MENU_ROW - 1, W - 48, LINE);
    }
}

static void drawModels() {
    clear(BG);
    drawTitleBar("Model");
    const app::ModelList *m = app::models;
    int n = m ? m->got : 0;
    const char *msg = nullptr;
    if (!m) msg = "Not enough memory for the list";
    else if (!app::s.connected && n == 0) msg = "Connect to the laptop first";
    else if (m->loading && n == 0) msg = "Loading models from the laptop...";
    else if (n == 0) msg = "The laptop sent no models";
    if (msg) {
        textCentered(font_body, 160, 220, msg, MUTED);
    } else {
        for (int r = 0; r < app::MODEL_ROWS; ++r) {
            int i = app::s.modelTop + r;
            if (i >= n) break;
            int y = app::MODEL_TOP + r * app::MODEL_ROW;
            if (i == app::s.modelSel) roundRect(10, y + 2, W - 20, app::MODEL_ROW - 4, 14, BUBBLE);
            bool cur = i == m->cur;
            if (cur) disc(26, y + app::MODEL_ROW / 2, 5, ACCENT);
            text(cur ? font_bold : font_body, 40, y + 6, m->name[i], INK);
            text(font_small, 40, y + 27, m->id[i], MUTED);
            hline(24, y + app::MODEL_ROW - 1, W - 48, LINE);
        }
        if (n > app::MODEL_ROWS) {
            char b[32];
            int k = fmtInt(b, app::s.modelTop + 1);
            b[k++] = '-';
            int last = app::s.modelTop + app::MODEL_ROWS < n ? app::s.modelTop + app::MODEL_ROWS : n;
            k += fmtInt(b + k, last);
            joinStr(b + k, (int)sizeof(b) - k, " of ", "");
            while (b[k]) ++k;
            fmtInt(b + k, n);
            textCentered(font_small, 160, app::MODEL_TOP + app::MODEL_ROWS * app::MODEL_ROW + 4, b, MUTED);
        }
    }
    drawButton(16, app::BUTTON_Y, 136, 44, "Back", false);
    drawButton(168, app::BUTTON_Y, 136, 44, n > app::MODEL_ROWS ? "More" : "Refresh", true);
}

static int putKV(int y, const char *k, const char *v) {
    text(font_small, 20, y, k, MUTED);
    text(font_body, 150, y - 2, v, INK);
    return y + 21;
}

static void drawDiag() {
    clear(BG);
    drawTitleBar("Link diagnostics");
    char b[64];
    int y = 66;
    y = putKV(y, "Transport", lnk::kindName(lnk::kind));
    {
        int n = 0;
        const char *os = osfix::osName();
        while (*os && n < 30) b[n++] = *os++;
        if (osfix::os == osfix::OS_UNKNOWN && osfix::build[0]) {
            b[n++] = ' '; b[n++] = '(';
            for (const char *q = osfix::build; *q && n < 50; ++q) b[n++] = *q;
            b[n++] = ')';
        }
        b[n] = 0;
        y = putKV(y, "Calculator OS", b);
    }
    y = putKV(y, "USB functions", osfix::usbFromLauncher ? "from launcher"
                                  : osfix::usbPatched     ? "added by app"
                                  : osfix::badChecks      ? "address check failed"
                                                          : "not available");
    const char *st = lnk::state == lnk::OPEN ? "open" : lnk::state == lnk::FAILED ? "open failed"
                     : lnk::state == lnk::UNSUPPORTED ? "not in this Hollyhock" : "closed";
    y = putKV(y, "Port", st);
    y = putKV(y, "Open result", lnk::statusName(lnk::stats.openCode));
    y = putKV(y, "Last write", lnk::statusName(lnk::stats.lastWriteCode));
    if (osfix::os == osfix::OS_UNKNOWN) {
        // unknown OS: show what the launcher resolved, so it can be added
        int n = 0;
        for (int sh = 28; sh >= 0; sh -= 4) b[n++] = "0123456789ABCDEF"[(osfix::lcdRefreshAddr >> sh) & 15];
        b[n++] = ' ';
        for (int sh = 28; sh >= 0; sh -= 4) b[n++] = "0123456789ABCDEF"[(osfix::getInputAddr >> sh) & 15];
        b[n] = 0;
        y = putKV(y, "OS fingerprint", b);
    }
    y = putKV(y, "Bridge", app::s.connected ? "answering" : "silent");
    fmtInt(b, (long)lnk::stats.rxBytes); y = putKV(y, "Bytes in", b);
    fmtInt(b, (long)lnk::stats.txBytes); y = putKV(y, "Bytes out", b);
    fmtInt(b, (long)lnk::stats.txBusy); y = putKV(y, "Writes refused", b);
    {
        int n = fmtInt(b, (long)app::s.framesIn);
        b[n++] = ' '; b[n++] = '/'; b[n++] = ' ';
        fmtInt(b + n, (long)app::s.framesOut);
        y = putKV(y, "Frames in / out", b);
    }
    fmtInt(b, lnk::txFree()); y = putKV(y, "TX free", b);
    y += 4;
    text(font_small, 20, y, "Last bytes received:", MUTED);
    y += 18;
    for (int row = 0; row < 2; ++row) {
        int n = 0;
        for (int i = 0; i < 16; ++i) {
            uint8_t v = lnk::stats.recent[(lnk::stats.recentPos + row * 16 + i) & 31];
            n += fmtHex2(b + n, v);
            b[n++] = ' ';
        }
        b[n] = 0;
        text(font_small, 20, y, b, INK);
        y += 16;
    }
    drawButton(16, 466, 136, 44, "Back", false);
    drawButton(168, 466, 136, 44, "Send ping", true);
}

static void drawHelp() {
    clear(BG);
    drawTitleBar("Keys & help");
    static const char *lines[] = {
        "EXE  send the message",
        "DEL  delete a character (hold on screen)",
        "Keyboard  show / hide the on-screen keys",
        "Up / Down  scroll the chat",
        "Left  page up    Right  jump to newest",
        "Clear  stop an answer / go back",
        "Clear twice  exit",
        "Digits, operators, x y z, ^ type directly",
        "",
        "On the laptop run:",
        "  python claude_bridge.py",
        "then pick Reconnect in the menu if the",
        "status line stays red.",
    };
    int y = 72;
    for (const char *l : lines) {
        text(font_small, 20, y, l, l[0] == ' ' ? ACCENT_DARK : INK);
        y += 22;
    }
    drawButton(16, 466, 288, 44, "Back", false);
}

void render() {
    app::computeLayout();
    if (app::s.screen == app::MENU) drawMenu();
    else if (app::s.screen == app::DIAG) drawDiag();
    else if (app::s.screen == app::HELP) drawHelp();
    else if (app::s.screen == app::MODELS) drawModels();
    else {
        clear(BG);
        drawChat();
        drawHeader();
        drawInput();
        drawKeyboard();
    }
    if (app::s.toastUntil) {
        int w = textWidth(font_small, app::s.toast) + 28;
        int y = app::s.screen == app::CHAT ? app::L.inputTop - 40 : 420;
        roundRect(160 - w / 2, y, w, 30, 15, INK);
        textCentered(font_small, 160, y + 7, app::s.toast, WHITE);
    }
}

void splash(const char *title, const char *line1, const char *line2) {
    clear(BG);
    burst(160, 190, 30, 5, ACCENT);
    textCentered(font_title, 160, 240, title, INK);
    if (line1) textCentered(font_small, 160, 280, line1, MUTED);
    if (line2) textCentered(font_small, 160, 300, line2, MUTED);
}

}  // namespace ui
