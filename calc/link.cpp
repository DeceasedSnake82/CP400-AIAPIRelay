#include "link.h"

#include <stdint.h>
#include <sdk/os/comm.h>
#include <sdk/os/serial.h>
#include <sdk/os/usb.h>

namespace lnk {

Kind kind = USB;
State state = CLOSED;
Stats stats;

// The SDK fills its function pointers from the launcher's symbol table at start-up.
// A symbol the launcher does not know keeps its placeholder value 0xDEAD....
// (sdk/os/functions/nolto/impl.cpp), so an older Hollyhock install can be detected.
static bool resolved(const void *fp) {
    uintptr_t v = reinterpret_cast<uintptr_t>(fp);
    return v != 0 && (v & 0xFFFF0000u) != 0xDEAD0000u;
}

bool supported(Kind k) {
    if (k == USB)
        return resolved((const void *)USB_Open) && resolved((const void *)USB_Read) &&
               resolved((const void *)USB_Write) && resolved((const void *)USB_PollRX);
    return resolved((const void *)Serial_Open) && resolved((const void *)Serial_Read) &&
           resolved((const void *)Serial_Write) && resolved((const void *)Serial_PollRX);
}

const char *kindName(Kind k) { return k == USB ? "USB" : "Serial"; }

const char *statusName(int code) {
    switch (code) {
    case COMM_OK: return "OK";
    case COMM_NO_DATA: return "NO_DATA";
    case COMM_BUSY: return "BUSY";
    case COMM_NOT_READY: return "NOT_READY";
    case COMM_ALREADY_OPEN: return "ALREADY_OPEN";
    case COMM_NOT_OPEN: return "NOT_OPEN";
    case COMM_EVENT: return "EVENT";
    case COMM_READY: return "READY";
    case COMM_ERROR: return "ERROR";
    case COMM_CANCELLED: return "CANCELLED";
    case COMM_NOT_INITIALISED: return "NOT_INIT";
    case COMM_INVALID_ARG: return "INVALID_ARG";
    case COMM_WOULD_BLOCK: return "WOULD_BLOCK";
    default: return "?";
    }
}

State open(Kind k) {
    close();
    kind = k;
    stats = Stats{};
    if (!supported(k)) {
        state = UNSUPPORTED;
        return state;
    }
    int code;
    if (k == USB) {
        code = USB_Open(MODE_USB);
    } else {
        Serial_Settings s{};
        s.bitrate = SERIAL_BITRATE_115200;
        s.parity = SERIAL_PARITY_NONE;
        s.data_length = SERIAL_DATA_LENGTH_8BIT;
        s.stop_bits = SERIAL_STOP_BITS_1;
        code = Serial_Open(&s);
    }
    stats.openCode = code;
    state = (code == COMM_OK || code == COMM_ALREADY_OPEN) ? OPEN : FAILED;
    return state;
}

void close() {
    if (state == OPEN) {
        if (kind == USB) {
            // USB_Open does not set the comm "open" flag, so force-close (see sdk usb.h).
            if (resolved((const void *)USB_ForceClose)) USB_ForceClose(MODE_USB);
            else if (resolved((const void *)USB_Close)) USB_Close();
        } else {
            Serial_Close(true);
        }
    }
    state = CLOSED;
}

int rxAvailable() {
    if (state != OPEN) return 0;
    return kind == USB ? (int)USB_PollRX() : (int)Serial_PollRX();
}

int txFree() {
    if (state != OPEN) return 0;
    return kind == USB ? (int)USB_PollTX() : (int)Serial_PollTX();
}

int read(uint8_t *buf, int max) {
    if (state != OPEN || max <= 0) return 0;
    int avail = rxAvailable();
    if (avail <= 0) return 0;
    if (avail > max) avail = max;
    uint16_t got = 0;
    int code = kind == USB ? USB_Read(buf, (uint16_t)avail, &got) : Serial_Read(buf, (uint16_t)avail, &got);
    stats.lastReadCode = code;
    if (code != COMM_OK) return 0;
    if (got > avail) got = (uint16_t)avail;
    stats.rxBytes += got;
    for (int i = 0; i < got; ++i) {
        stats.recent[stats.recentPos] = buf[i];
        stats.recentPos = (uint8_t)((stats.recentPos + 1) & 31);
    }
    return got;
}

int write(const uint8_t *buf, int n) {
    if (state != OPEN || n <= 0) return 0;
    int room = txFree();
    // If the OS reports no room, still try a small chunk: the status code tells us the truth.
    int chunk = room > 0 ? (n < room ? n : room) : (n < 32 ? n : 32);
    int code = kind == USB ? USB_Write(buf, (uint16_t)chunk) : Serial_Write(buf, (uint16_t)chunk);
    stats.lastWriteCode = code;
    if (code != COMM_OK) {
        ++stats.txBusy;
        return 0;
    }
    stats.txBytes += chunk;
    return chunk;
}

}  // namespace lnk
