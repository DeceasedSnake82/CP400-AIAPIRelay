// Claude chat for the Casio fx-CP400 (Hollyhock-3).
// SDK glue: event loop, pacing, connecting. Logic lives in app.cpp, drawing in ui.cpp.
#include <appdef.h>
#include <sdk/os/input.h>
#include <sdk/os/lcd.h>
#include <sdk/os/misc.h>

#include "app.h"
#include "chat.h"
#include "gfx.h"
#include "link.h"
#include "osfix.h"
#include "ui.h"

APP_NAME("Claude Chat")
APP_DESCRIPTION("Chat with Claude through your laptop (USB). Needs claude_bridge.py on the PC.")
APP_AUTHOR("CP400-AIAPIRelay")
APP_VERSION("1.0.0")

static bool fnResolved(const void *fp) {
    uintptr_t v = reinterpret_cast<uintptr_t>(fp);
    return v != 0 && (v & 0xFFFF0000u) != 0xDEAD0000u;
}

static void sleepMs(unsigned ms) {
    if (fnResolved((const void *)ETMU_Sleep)) {
        ETMU_Sleep(ms);
    } else {
        // Older launcher without ETMU_Sleep: rough busy wait.
        for (volatile unsigned i = 0; i < ms * 20000u; ++i) {}
    }
}

static void present() {
    ui::render();
    LCD_Refresh();
}

static void connect() {
    using namespace lnk;
    const Kind k = lnk::kind;
    if (!supported(k)) {
        lnk::state = UNSUPPORTED;
        app::toast(k == USB ? "No USB for this OS - see Menu > Link diagnostics" : "No serial functions");
        return;
    }
    if (k == USB)
        ui::splash("Connecting", "Connect the USB cable to the laptop", "and run claude_bridge.py. Clear cancels.");
    else
        ui::splash("Opening serial", "3-pin link port, 115200 baud", nullptr);
    LCD_Refresh();
    State st = open(k);
    app::onLinkOpened();
    if (st == OPEN) app::toast(k == USB ? "USB port open" : "Serial port open");
    else app::toast("Could not open the port (see menu > diagnostics)");
}

// Shown if the heap allocations fail (no fonts yet, so no text): a red screen until a key is pressed.
static void outOfMemory() {
    gfx::clear(gfx::rgb(200, 40, 40));
    LCD_Refresh();
    for (;;) {
        struct Input_Event ev;
        uint8_t *p = reinterpret_cast<uint8_t *>(&ev);
        for (unsigned i = 0; i < sizeof(ev); ++i) p[i] = 0;
        GetInput(&ev, 0, 0x10);
        if (ev.type == EVENT_KEY && ev.data.key.direction == KEY_PRESSED) return;
        if (ev.type == EVENT_NONE) sleepMs(20);
    }
}

int main() {
    gfx::init();
    if (!fonts::init() || !chat::init()) {
        outOfMemory();
        chat::release();
        fonts::release();
        return 0;
    }
    osfix::apply();
    app::init();
    connect();

    uint32_t lastBlink = 0;
    unsigned dt = 0;
    for (;;) {
        // 1. input
        for (int n = 0; n < 32; ++n) {
            struct Input_Event ev;
            uint8_t *p = reinterpret_cast<uint8_t *>(&ev);
            for (unsigned i = 0; i < sizeof(ev); ++i) p[i] = 0;
            GetInput(&ev, 0, 0x10);
            if (ev.type == EVENT_KEY) {
                if (ev.data.key.direction == KEY_PRESSED) app::onKey((uint16_t)ev.data.key.keyCode);
            } else if (ev.type == EVENT_TOUCH) {
                app::onTouch((int)ev.data.touch_single.direction, ev.data.touch_single.p1_x, ev.data.touch_single.p1_y);
            } else if (ev.type == EVENT_NONE) {
                break;
            }
        }
        if (app::s.wantQuit) break;

        // 2. link
        if (app::s.wantConnect) {
            app::s.wantConnect = false;
            connect();
            dt = 0;
        }
        app::pumpLink();

        // 3. time
        bool anim = app::tick(dt);
        uint32_t blink = app::s.now / 530;
        if (blink != lastBlink && app::s.screen == app::CHAT) { lastBlink = blink; app::s.dirty = true; }

        // 4. draw
        if (app::s.dirty || anim) {
            app::s.dirty = false;
            present();
            dt = 18;  // rough cost of a frame; only drives animations and timeouts
        } else {
            sleepMs(8);
            dt = 9;
        }
    }
    lnk::close();
    app::release();
    chat::release();
    fonts::release();
    return 0;
}
