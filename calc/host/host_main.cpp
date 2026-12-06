// Host simulator for the calculator app.
//
// Runs the unchanged calculator sources on a PC: the SDK function pointers are defined
// here, the USB port is replaced by a TCP connection to claude_bridge.py
// (--transport tcp), input comes from a script and frames are saved as PPM screenshots.
//
//   ./cpchat_sim script.txt [port] [outdir]
//
// Script commands (one per line, # comments):
//   tap X Y           touch the screen
//   drag X Y1 Y2      vertical drag
//   type TEXT...      type with the on-screen keyboard (switches layers as needed)
//   key NAME          physical key: EXE CLEAR UP DOWN LEFT RIGHT KEYBOARD BACKSPACE SHIFT 0-9 ...
//   wait MS           let the app run
//   waitreply MS      wait until the answer finished (or timeout)
//   shot NAME         save NAME.ppm
//   quit
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <string>
#include <vector>

#include <sdk/os/comm.h>
#include <sdk/os/input.h>
#include <sdk/os/lcd.h>
#include <sdk/os/serial.h>
#include <sdk/os/usb.h>

#include "../app.h"
#include "../chat.h"
#include "../keyboard.h"

// ------------------------------------------------------------------ fake hardware

static uint16_t g_vram[320 * 528];
static uint16_t g_panel[320 * 528];
static int g_port = 7878;
static std::string g_outdir = ".";
static int g_sock = -1;
static std::vector<uint8_t> g_rx;

static double nowMs() {
    timeval tv;
    gettimeofday(&tv, nullptr);
    return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0;
}

static void pumpSocket() {
    if (g_sock < 0) return;
    uint8_t buf[4096];
    for (;;) {
        ssize_t n = recv(g_sock, buf, sizeof(buf), MSG_DONTWAIT);
        if (n > 0) { g_rx.insert(g_rx.end(), buf, buf + n); continue; }
        if (n == 0) { close(g_sock); g_sock = -1; }
        break;
    }
}

static Comm_Status simOpen() {
    if (g_sock >= 0) return COMM_OK;
    for (int attempt = 0; attempt < 20; ++attempt) {
        int fd = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons((uint16_t)g_port);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (connect(fd, (sockaddr *)&a, sizeof(a)) == 0) {
            int one = 1;
            setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
            g_sock = fd;
            return COMM_OK;
        }
        close(fd);
        usleep(100000);
    }
    return COMM_NOT_READY;
}

extern "C" {
static Comm_Status f_open(uint16_t) { return simOpen(); }
static Comm_Status f_close() { if (g_sock >= 0) close(g_sock); g_sock = -1; return COMM_OK; }
static Comm_Status f_force(uint16_t) { return f_close(); }
static Comm_Status f_isopen() { return g_sock >= 0 ? COMM_OK : COMM_NOT_OPEN; }
static uint16_t f_pollrx() { pumpSocket(); return (uint16_t)(g_rx.size() > 4096 ? 4096 : g_rx.size()); }
static uint16_t f_polltx() { return g_sock >= 0 ? 1024 : 0; }
static Comm_Status f_read(void *out, uint16_t sz, uint16_t *count) {
    pumpSocket();
    size_t n = g_rx.size() < sz ? g_rx.size() : sz;
    memcpy(out, g_rx.data(), n);
    g_rx.erase(g_rx.begin(), g_rx.begin() + n);
    *count = (uint16_t)n;
    return COMM_OK;
}
static Comm_Status f_write(const void *buf, uint16_t count) {
    if (g_sock < 0) return COMM_NOT_OPEN;
    ssize_t n = send(g_sock, buf, count, MSG_NOSIGNAL);
    return n == count ? COMM_OK : COMM_BUSY;
}
static Comm_Status f_sopen(const Serial_Settings *) { return simOpen(); }
static Comm_Status f_sclose(bool) { return f_close(); }

Comm_Status (*USB_Open)(uint16_t) = f_open;
Comm_Status (*USB_IsOpen)(void) = f_isopen;
Comm_Status (*USB_Close)(void) = f_close;
Comm_Status (*USB_ForceClose)(uint16_t) = f_force;
Comm_Status (*USB_Read)(void *, uint16_t, uint16_t *) = f_read;
uint16_t (*USB_PollRX)(void) = f_pollrx;
uint16_t (*USB_PollTX)(void) = f_polltx;
Comm_Status (*USB_Write)(const void *, uint16_t) = f_write;
Comm_Status (*Serial_Open)(const Serial_Settings *) = f_sopen;
Comm_Status (*Serial_Close)(bool) = f_sclose;
Comm_Status (*Serial_Read)(void *, uint16_t, uint16_t *) = f_read;
uint16_t (*Serial_PollRX)(void) = f_pollrx;
uint16_t (*Serial_PollTX)(void) = f_polltx;
Comm_Status (*Serial_Write)(const void *, uint16_t) = f_write;

static void f_sleep(unsigned ms) { usleep(ms * 1000); }
void (*ETMU_Sleep)(unsigned) = f_sleep;

static uint16_t *f_vram() { return g_vram; }
uint16_t *(*_FP_LCD_GetVRAMAddress)() = f_vram;
static void f_refresh() { memcpy(g_panel, g_vram, sizeof(g_panel)); }
void (*LCD_Refresh)() = f_refresh;
}

// ------------------------------------------------------------------ script

struct Pending { int type; int dir; int x, y; uint16_t key; };
static std::vector<Pending> g_events;  // queued input events
static std::vector<std::string> g_script;
static size_t g_line = 0;
static double g_waitUntil = 0;
static bool g_waitReply = false;
static int g_typePos = -1;
static std::string g_typeText;
static int g_typeAttempts = 0;

static void shot(const std::string &name) {
    std::string path = g_outdir + "/" + name + ".ppm";
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) { perror(path.c_str()); return; }
    fprintf(f, "P6\n320 528\n255\n");
    for (int i = 0; i < 320 * 528; ++i) {
        uint16_t c = g_panel[i];
        uint8_t rgb[3] = {(uint8_t)((c >> 11) << 3 | (c >> 13)), (uint8_t)(((c >> 5) & 63) << 2 | ((c >> 9) & 3)),
                          (uint8_t)((c & 31) << 3 | ((c >> 2) & 7))};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    fprintf(stderr, "[sim] shot %s\n", path.c_str());
}

static void tap(int x, int y) {
    g_events.push_back({EVENT_TOUCH, TOUCH_DOWN, x, y, 0});
    g_events.push_back({EVENT_TOUCH, TOUCH_UP, x, y, 0});
}

static uint16_t keyByName(const std::string &n) {
    struct { const char *n; uint16_t k; } t[] = {
        {"EXE", KEYCODE_EXE}, {"CLEAR", KEYCODE_POWER_CLEAR}, {"UP", KEYCODE_UP}, {"DOWN", KEYCODE_DOWN},
        {"LEFT", KEYCODE_LEFT}, {"RIGHT", KEYCODE_RIGHT}, {"KEYBOARD", KEYCODE_KEYBOARD},
        {"BACKSPACE", KEYCODE_BACKSPACE}, {"SHIFT", KEYCODE_SHIFT}, {"PLUS", KEYCODE_PLUS},
        {"MINUS", KEYCODE_MINUS}, {"TIMES", KEYCODE_TIMES}, {"DIVIDE", KEYCODE_DIVIDE}, {"POWER", KEYCODE_POWER},
        {"X", KEYCODE_X}, {"EQUALS", KEYCODE_EQUALS}, {"DOT", KEYCODE_DOT},
    };
    for (auto &e : t) if (n == e.n) return e.k;
    if (n.size() == 1 && n[0] >= '0' && n[0] <= '9') return (uint16_t)n[0];
    fprintf(stderr, "[sim] unknown key %s\n", n.c_str());
    return 0;
}

// Type one character by tapping the right on-screen key. Returns true when typed.
static bool typeChar(char c) {
    app::computeLayout();
    for (int i = 0; i < app::L.nKeys; ++i) {
        const kb::Key &k = app::L.keys[i];
        if ((k.action == kb::CHAR && kb::charFor(k) == (uint8_t)c) || (c == ' ' && k.action == kb::SPACE)) {
            tap(k.x + k.w / 2, k.y + k.h / 2);
            return true;
        }
    }
    // not on this layer/case: press shift or switch layer
    bool isLetter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    for (int i = 0; i < app::L.nKeys; ++i) {
        const kb::Key &k = app::L.keys[i];
        if (isLetter && kb::layer == kb::LETTERS && k.action == kb::SHIFT) { tap(k.x + 5, k.y + 5); return false; }
        if (!isLetter && k.action == kb::LAYER) {
            // cycle LETTERS -> NUMBERS -> SYMBOLS -> NUMBERS...: prefer a key that leads somewhere new
            if (kb::layer == kb::LETTERS || (kb::layer == kb::NUMBERS && k.value == kb::SYMBOLS) ||
                (kb::layer == kb::SYMBOLS && k.value == kb::NUMBERS && g_typeAttempts < 2) ||
                (kb::layer == kb::SYMBOLS && k.value == kb::LETTERS && g_typeAttempts >= 2)) {
                tap(k.x + k.w / 2, k.y + k.h / 2);
                return false;
            }
        }
        if (isLetter && kb::layer != kb::LETTERS && k.action == kb::LAYER && k.value == kb::LETTERS) {
            tap(k.x + k.w / 2, k.y + k.h / 2);
            return false;
        }
    }
    return false;
}

static void runScript() {
    double t = nowMs();
    if (!g_events.empty()) return;
    if (t < g_waitUntil) {
        if (!g_waitReply) return;
        bool done = app::s.reply == app::R_IDLE;
        for (int i = 0; i < chat::count; ++i) if (chat::msgs[i].shown < chat::msgs[i].len) done = false;
        if (!done) return;
        g_waitReply = false;
    }
    g_waitReply = false;
    if (g_typePos >= 0) {
        if (g_typePos >= (int)g_typeText.size()) { g_typePos = -1; }
        else {
            if (typeChar(g_typeText[g_typePos])) { ++g_typePos; g_typeAttempts = 0; }
            else if (++g_typeAttempts > 6) { fprintf(stderr, "[sim] cannot type '%c'\n", g_typeText[g_typePos]); ++g_typePos; g_typeAttempts = 0; }
            return;
        }
    }
    while (g_line < g_script.size()) {
        std::string l = g_script[g_line++];
        if (l.empty() || l[0] == '#') continue;
        char cmd[32] = {0};
        sscanf(l.c_str(), "%31s", cmd);
        std::string c = cmd;
        const char *rest = l.c_str() + c.size();
        while (*rest == ' ') ++rest;
        if (c == "tap") { int x, y; sscanf(rest, "%d %d", &x, &y); tap(x, y); return; }
        if (c == "drag") {
            int x, y1, y2; sscanf(rest, "%d %d %d", &x, &y1, &y2);
            g_events.push_back({EVENT_TOUCH, TOUCH_DOWN, x, y1, 0});
            for (int k = 1; k <= 8; ++k) g_events.push_back({EVENT_TOUCH, TOUCH_HOLD_DRAG, x, y1 + (y2 - y1) * k / 8, 0});
            g_events.push_back({EVENT_TOUCH, TOUCH_UP, x, y2, 0});
            return;
        }
        if (c == "type") { g_typeText = rest; g_typePos = 0; g_typeAttempts = 0; return; }
        if (c == "key") { g_events.push_back({EVENT_KEY, KEY_PRESSED, 0, 0, keyByName(rest)}); return; }
        if (c == "wait") { g_waitUntil = t + atof(rest); return; }
        if (c == "waitreply") { g_waitUntil = t + atof(rest); g_waitReply = true; return; }
        if (c == "shot") { shot(rest); continue; }
        if (c == "quit") { app::s.wantQuit = true; return; }
        fprintf(stderr, "[sim] bad line: %s\n", l.c_str());
    }
    app::s.wantQuit = true;  // end of script
}

extern "C" {
static int f_getinput(Input_Event *ev, uint32_t, uint32_t) {
    runScript();
    if (g_events.empty()) { ev->type = EVENT_NONE; return 0; }
    Pending p = g_events.front();
    g_events.erase(g_events.begin());
    ev->type = (Input_EventType)p.type;
    if (p.type == EVENT_KEY) {
        ev->data.key.direction = (Input_KeyEventType)p.dir;
        ev->data.key.keyCode = (Input_Keycode)p.key;
    } else {
        ev->data.touch_single.direction = (Input_TouchEventType)p.dir;
        ev->data.touch_single.p1_x = p.x;
        ev->data.touch_single.p1_y = p.y;
    }
    return 0;
}
int (*GetInput)(Input_Event *, uint32_t, uint32_t) = f_getinput;
}

int cpchat_main();

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s script.txt [port] [outdir]\n", argv[0]);
        return 2;
    }
    FILE *f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 2; }
    char line[1024];
    while (fgets(line, sizeof(line), f)) {
        size_t n = strlen(line);
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        g_script.push_back(line);
    }
    fclose(f);
    if (argc > 2) g_port = atoi(argv[2]);
    if (argc > 3) g_outdir = argv[3];
    return cpchat_main();
}
