#include "proto.h"

namespace proto {

uint8_t crc8(const uint8_t *p, int n, uint8_t crc) {
    // CRC-8, polynomial 0x07, init 0, no reflection (same as bridge/protocol.py)
    for (int i = 0; i < n; ++i) {
        crc ^= p[i];
        for (int k = 0; k < 8; ++k) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
    }
    return crc;
}

int encode(uint8_t type, const uint8_t *payload, int len, uint8_t *out) {
    if (len > MAX_PAYLOAD) len = MAX_PAYLOAD;
    if (len < 0) len = 0;
    out[0] = SYNC0;
    out[1] = SYNC1;
    out[2] = type;
    out[3] = (uint8_t)len;
    for (int i = 0; i < len; ++i) out[4 + i] = payload[i];
    out[4 + len] = crc8(out + 2, len + 2);
    return len + 5;
}

bool Decoder::feed(uint8_t b, Frame &f) {
    switch (st) {
    case S0:
        if (b == SYNC0) st = S1;
        return false;
    case S1:
        if (b == SYNC1) st = TYPE;
        else if (b != SYNC0) st = S0;
        return false;
    case TYPE:
        type = b;
        crc = crc8(&b, 1);
        st = LEN;
        return false;
    case LEN:
        len = b;
        crc = crc8(&b, 1, crc);
        pos = 0;
        f.type = type;
        f.len = len;
        st = len ? DATA : CRC;
        return false;
    case DATA:
        f.data[pos++] = b;
        crc = crc8(&b, 1, crc);
        if (pos == len) st = CRC;
        return false;
    case CRC:
        st = S0;
        if (b == crc) {
            f.data[f.len] = 0;
            return true;
        }
        ++badFrames;
        return false;
    }
    st = S0;
    return false;
}

}  // namespace proto
