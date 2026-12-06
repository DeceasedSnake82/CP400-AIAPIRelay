#pragma once
#include <stdint.h>

// Fills in the USB (and sleep) function pointers when the installed Hollyhock launcher is too old to
// provide them. The OS is identified by its build string in ROM (0x814FFFE0, the same "safe guard" the
// SDK checks) and cross-checked with addresses the launcher did resolve (LCD_Refresh, GetInput). The USB
// addresses come from Hollyhock-3's versions/<os>/addresses.json, and each one is sanity-checked (a
// function must start right after the previous one returns) before it is used.
namespace osfix {

enum Os : uint8_t { OS_UNKNOWN, OS_2000, OS_7002, OS_7003 };

extern Os os;
extern bool usbFromLauncher;  // launcher provided USB itself
extern bool usbPatched;       // we filled in the USB pointers
extern uint8_t badChecks;     // number of addresses that failed the sanity check
extern uint32_t lcdRefreshAddr, getInputAddr;
extern char build[17];         // OS build string from ROM, e.g. "2023.0209.1500"

void apply();
#ifdef CPCHAT_HOST
extern const uint8_t *(*testMem)(uint32_t addr);  // fake ROM for tests
#endif
const char *osName();

}  // namespace osfix
