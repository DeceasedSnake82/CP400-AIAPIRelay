// Tests calc/osfix.cpp against a fake OS ROM: OS identification and the function-start check.
#include <stdio.h>
#include <string.h>

#include <sdk/os/input.h>
#include <sdk/os/lcd.h>
#include <sdk/os/misc.h>
#include <sdk/os/usb.h>

#include "../osfix.h"

#define DEAD(n) reinterpret_cast<decltype(n)>(0xDEAD0101)
Comm_Status (*USB_Open)(uint16_t);
Comm_Status (*USB_Close)(void);
Comm_Status (*USB_ForceClose)(uint16_t);
Comm_Status (*USB_Read)(void *, uint16_t, uint16_t *);
Comm_Status (*USB_Write)(const void *, uint16_t);
uint16_t (*USB_PollRX)(void);
uint16_t (*USB_PollTX)(void);
void (*ETMU_Sleep)(unsigned);
void (*LCD_Refresh)();
int (*GetInput)(Input_Event *, uint32_t, uint32_t);

static int failures = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++failures; } \
    } while (0)

// Fake ROM: 8 MB of code at 0x80000000 plus the build string at 0x814FFFE0.
static uint8_t code[0x800000];
static uint8_t tail[32];
static const uint8_t *mem(uint32_t a) {
    if (a >= 0x80000000u && a < 0x80800000u) return &code[a - 0x80000000u];
    if (a >= 0x814FFFE0u && a < 0x81500000u) return &tail[a - 0x814FFFE0u];
    return nullptr;
}
static void put16(uint32_t a, uint16_t w) {
    code[a - 0x80000000u] = (uint8_t)(w >> 8);
    code[a - 0x80000000u + 1] = (uint8_t)w;
}
// previous function ends "rts; delay slot", optionally followed by a nop
static void markStart(uint32_t a, bool withNop) {
    if (withNop) { put16(a - 2, 0x0009); put16(a - 4, 0x6EF6); put16(a - 6, 0x000B); }
    else { put16(a - 2, 0x6EF6); put16(a - 4, 0x000B); }
}

static void reset(const char *build, uint32_t lcd, uint32_t input) {
    memset(code, 0x11, sizeof(code));
    memset(tail, 0, sizeof(tail));
    if (build) memcpy(tail, build, strlen(build));
    USB_Open = DEAD(USB_Open); USB_Close = DEAD(USB_Close); USB_ForceClose = DEAD(USB_ForceClose);
    USB_Read = DEAD(USB_Read); USB_Write = DEAD(USB_Write); USB_PollRX = DEAD(USB_PollRX);
    USB_PollTX = DEAD(USB_PollTX); ETMU_Sleep = DEAD(ETMU_Sleep);
    LCD_Refresh = reinterpret_cast<void (*)()>(lcd);
    GetInput = reinterpret_cast<decltype(GetInput)>(input);
    osfix::os = osfix::OS_UNKNOWN;
    osfix::usbPatched = osfix::usbFromLauncher = false;
    osfix::badChecks = 0;
}

static void mark7002(bool nop) {
    const uint32_t a[] = {0x80071456, 0x800a6456, 0x800a60d4, 0x800a6094, 0x800a6100, 0x800a6114, 0x80085f54};
    for (uint32_t x : a) markStart(x, nop);
}

int main() {
    osfix::testMem = mem;

    // OS 7002: identified, addresses patched
    reset("2023.0209.1500", 0x800373ac, 0x8007da68);
    mark7002(false);
    osfix::apply();
    CHECK(osfix::os == osfix::OS_7002);
    CHECK(osfix::usbPatched);
    CHECK(reinterpret_cast<uintptr_t>(USB_Open) == 0x80071456);
    CHECK(reinterpret_cast<uintptr_t>(USB_PollTX) == 0x800a6114);
    CHECK(reinterpret_cast<uintptr_t>(ETMU_Sleep) == 0x80085f54);
    CHECK(strcmp(osfix::osName(), "2.01.7002") == 0);

    // OS 7003 uses the 7002 addresses; nop padding accepted
    reset("2025.0422.1323", 0x800373ac, 0x8007da68);
    mark7002(true);
    osfix::apply();
    CHECK(osfix::os == osfix::OS_7003);
    CHECK(osfix::usbPatched);
    CHECK(reinterpret_cast<uintptr_t>(USB_Read) == 0x800a60d4);

    // OS 2000
    reset("2017.0512.1515", 0x8003733e, 0x8007ce2c);
    {
        const uint32_t a[] = {0x8007083a, 0x800a54a6, 0x800a5124, 0x800a50e4, 0x800a5150, 0x800a5164};
        for (uint32_t x : a) markStart(x, false);
    }
    osfix::apply();
    CHECK(osfix::os == osfix::OS_2000);
    CHECK(osfix::usbPatched);
    CHECK(reinterpret_cast<uintptr_t>(USB_Open) == 0x8007083a);
    CHECK(reinterpret_cast<uintptr_t>(ETMU_Sleep) & 0xDEAD0000u);  // sleep not marked: left alone

    // build string and fingerprint disagree: nothing patched
    reset("2023.0209.1500", 0x8003733e, 0x8007ce2c);
    mark7002(false);
    osfix::apply();
    CHECK(osfix::os == osfix::OS_UNKNOWN);
    CHECK(!osfix::usbPatched);
    CHECK((reinterpret_cast<uintptr_t>(USB_Open) & 0xFFFF0000u) == 0xDEAD0000u);

    // unknown OS (7001): nothing patched, build string reported
    reset("2020.0101.0000", 0x8003735e, 0x8007cf64);
    osfix::apply();
    CHECK(osfix::os == osfix::OS_UNKNOWN);
    CHECK(!osfix::usbPatched);
    CHECK(strcmp(osfix::build, "2020.0101.0000") == 0);

    // right OS but the code does not look like function starts: refuse
    reset("2023.0209.1500", 0x800373ac, 0x8007da68);
    osfix::apply();
    CHECK(osfix::os == osfix::OS_7002);
    CHECK(!osfix::usbPatched);
    CHECK(osfix::badChecks == 6);
    CHECK((reinterpret_cast<uintptr_t>(USB_Write) & 0xFFFF0000u) == 0xDEAD0000u);

    // one address off: refuse everything
    reset("2023.0209.1500", 0x800373ac, 0x8007da68);
    mark7002(false);
    put16(0x800a6100 - 4, 0x1234);
    osfix::apply();
    CHECK(!osfix::usbPatched && osfix::badChecks == 1);

    // launcher already provides USB: leave it alone
    reset("2023.0209.1500", 0x800373ac, 0x8007da68);
    USB_Open = reinterpret_cast<decltype(USB_Open)>(0x80001000);
    USB_Read = reinterpret_cast<decltype(USB_Read)>(0x80001010);
    USB_Write = reinterpret_cast<decltype(USB_Write)>(0x80001020);
    USB_PollRX = reinterpret_cast<decltype(USB_PollRX)>(0x80001030);
    osfix::apply();
    CHECK(osfix::usbFromLauncher && !osfix::usbPatched);
    CHECK(reinterpret_cast<uintptr_t>(USB_Open) == 0x80001000);

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("all osfix tests passed\n");
    return 0;
}
