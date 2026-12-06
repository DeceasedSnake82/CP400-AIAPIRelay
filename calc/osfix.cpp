#include "osfix.h"

#include <sdk/os/input.h>
#include <sdk/os/lcd.h>
#include <sdk/os/misc.h>
#include <sdk/os/usb.h>

namespace osfix {

Os os = OS_UNKNOWN;
bool usbFromLauncher = false, usbPatched = false;
uint8_t badChecks = 0;
uint32_t lcdRefreshAddr = 0, getInputAddr = 0;
char build[17];

#ifdef CPCHAT_HOST
const uint8_t *(*testMem)(uint32_t addr) = nullptr;
static uint8_t peek8(uint32_t a) {
    const uint8_t *p = testMem ? testMem(a) : nullptr;
    return p ? *p : 0;
}
static uint16_t peek16(uint32_t a) { return (uint16_t)(peek8(a) << 8 | peek8(a + 1)); }
#else
static uint8_t peek8(uint32_t a) { return *reinterpret_cast<const volatile uint8_t *>(a); }
static uint16_t peek16(uint32_t a) { return *reinterpret_cast<const volatile uint16_t *>(a); }  // big-endian CPU
#endif

static bool resolved(uintptr_t v) { return v != 0 && (v & 0xFFFF0000u) != 0xDEAD0000u; }

struct Table {
    const char *build;              // ROM build string (addresses.json "safeGuard")
    uint32_t lcdRefresh, getInput;  // fingerprint
    uint32_t open, close, forceClose, read, write, pollRX, pollTX, sleep;
};

// From hollyhock-3 versions/v02.01.2000.0000 and v02.01.7002.0001 addresses.json.
// OS 2.01.7003 (build 2025.0422.1323) has the same addresses as 7002 for every function Hollyhock lists
// between 0x8005C000 and 0x80150000, including the neighbours of the USB functions, so it uses 7002's.
static const Table T2000 = {"2017.0512.1515", 0x8003733e, 0x8007ce2c, 0x8007083a, 0x8007090c, 0x800a54a6,
                            0x800a5124, 0x800a50e4, 0x800a5150, 0x800a5164, 0x800852bc};
static const Table T7002 = {"2023.0209.1500", 0x800373ac, 0x8007da68, 0x80071456, 0x80071528, 0x800a6456,
                            0x800a60d4, 0x800a6094, 0x800a6100, 0x800a6114, 0x80085f54};

// A function in the OS ROM starts right after the previous one ends with rts / jmp / bra (+ delay
// slot), possibly followed by one alignment nop. Random addresses inside code rarely pass this.
static bool looksLikeFunctionStart(uint32_t a) {
    if ((a & 1) || a < 0x80000000u || a >= 0x80800000u) return false;
    for (int back = 2; back <= 3; ++back) {
        if (back == 3 && peek16(a - 2) != 0x0009) break;  // skip at most one alignment nop
        uint16_t w = peek16(a - 2 * back);
        if (w == 0x000B) return true;               // rts
        if ((w & 0xF0FF) == 0x402B) return true;    // jmp @rn
    }
    return false;
}

static bool sameBuild(const char *want) {
    for (int i = 0; want[i]; ++i)
        if (build[i] != want[i]) return false;
    return true;
}

static void readBuild() {
    for (int i = 0; i < 17; ++i) build[i] = 0;
    for (int i = 0; i < 16; ++i) {
        char c = (char)peek8(0x814FFFE0u + i);
        if (c < 0x20 || c >= 0x7F) break;
        build[i] = c;
    }
}

void apply() {
    readBuild();
    lcdRefreshAddr = (uint32_t)(uintptr_t)LCD_Refresh;
    getInputAddr = (uint32_t)(uintptr_t)GetInput;
    const bool fp7002 = lcdRefreshAddr == T7002.lcdRefresh && getInputAddr == T7002.getInput;
    if (sameBuild(T2000.build) && lcdRefreshAddr == T2000.lcdRefresh && getInputAddr == T2000.getInput) os = OS_2000;
    else if (sameBuild(T7002.build) && fp7002) os = OS_7002;
    else if (sameBuild("2025.0422.1323") && fp7002) os = OS_7003;

    usbFromLauncher = resolved((uintptr_t)USB_Open) && resolved((uintptr_t)USB_Read) &&
                      resolved((uintptr_t)USB_Write) && resolved((uintptr_t)USB_PollRX);
    if (usbFromLauncher || os == OS_UNKNOWN) return;

    const Table &t = os == OS_2000 ? T2000 : T7002;
    const uint32_t check[] = {t.open, t.forceClose, t.read, t.write, t.pollRX, t.pollTX};
    badChecks = 0;
    for (uint32_t a : check)
        if (!looksLikeFunctionStart(a)) ++badChecks;
    if (badChecks) return;

    USB_Open = reinterpret_cast<decltype(USB_Open)>(t.open);
    USB_Close = reinterpret_cast<decltype(USB_Close)>(t.close);
    USB_ForceClose = reinterpret_cast<decltype(USB_ForceClose)>(t.forceClose);
    USB_Read = reinterpret_cast<decltype(USB_Read)>(t.read);
    USB_Write = reinterpret_cast<decltype(USB_Write)>(t.write);
    USB_PollRX = reinterpret_cast<decltype(USB_PollRX)>(t.pollRX);
    USB_PollTX = reinterpret_cast<decltype(USB_PollTX)>(t.pollTX);
    if (!resolved((uintptr_t)ETMU_Sleep) && looksLikeFunctionStart(t.sleep))
        ETMU_Sleep = reinterpret_cast<decltype(ETMU_Sleep)>(t.sleep);
    usbPatched = true;
}

const char *osName() {
    switch (os) {
    case OS_2000: return "2.01.2000";
    case OS_7002: return "2.01.7002";
    case OS_7003: return "2.01.7003";
    default: return "unknown";
    }
}

}  // namespace osfix
