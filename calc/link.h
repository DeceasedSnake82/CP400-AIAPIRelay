#pragma once
#include <stdint.h>

// Byte transport to the laptop: USB (default) or the 3-pin serial port.
namespace lnk {

enum Kind : uint8_t { USB = 0, SERIAL = 1 };
enum State : uint8_t { CLOSED, OPEN, FAILED, UNSUPPORTED };

struct Stats {
    uint32_t rxBytes, txBytes, txBusy;
    int openCode;       // last Comm_Status returned by the open call
    int lastWriteCode;  // last Comm_Status returned by a write
    int lastReadCode;
    uint8_t recent[32]; // last bytes received (ring)
    uint8_t recentPos;
};

extern Kind kind;
extern State state;
extern Stats stats;

bool supported(Kind k);        // false if the launcher did not provide the OS functions
const char *kindName(Kind k);
// Opens the port. For USB this may wait for the cable/host; Clear aborts (OS behaviour).
State open(Kind k);
void close();
int read(uint8_t *buf, int max);       // non-blocking, returns bytes read
int write(const uint8_t *buf, int n);  // non-blocking, returns bytes accepted
int rxAvailable();
int txFree();
const char *statusName(int code);

}  // namespace lnk
