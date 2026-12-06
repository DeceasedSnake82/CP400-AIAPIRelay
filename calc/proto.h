#pragma once
#include <stdint.h>

// Link protocol, see docs/PROTOCOL.md. Kept free of SDK calls so it runs in host tests.
//
// frame = 0xA5 0x5A type len payload[len] crc8(type, len, payload)
namespace proto {

constexpr uint8_t SYNC0 = 0xA5, SYNC1 = 0x5A;
constexpr int MAX_PAYLOAD = 255;
constexpr int VERSION = 1;

// calculator -> laptop
constexpr uint8_t C_HELLO = 'H';    // payload: "CPCHAT" + version byte
constexpr uint8_t C_TEXT = 'M';     // part of the user's message
constexpr uint8_t C_SEND = 'S';     // message complete, please answer
constexpr uint8_t C_NEW = 'N';      // start a new conversation
constexpr uint8_t C_CANCEL = 'C';   // stop the current answer
constexpr uint8_t C_PING = 'P';     // keep-alive
constexpr uint8_t C_ACK = 'A';      // 2 bytes BE: reply bytes consumed since last ACK
constexpr uint8_t C_MODELS = 'L';   // send me the model list
constexpr uint8_t C_MODEL = 'O';    // use this model (payload: model id)

// laptop -> calculator
constexpr uint8_t L_HELLO = 'h';    // payload: model name
constexpr uint8_t L_TEXT = 't';     // part of the answer
constexpr uint8_t L_END = 'e';      // answer finished (payload: optional note)
constexpr uint8_t L_ERROR = 'x';    // error text (answer finished)
constexpr uint8_t L_PONG = 'p';
constexpr uint8_t L_STATUS = 's';   // short status text ("thinking", "searching")
constexpr uint8_t L_MODEL = 'l';    // model list entry: index, total, flags (1 = current), id, 0, name

uint8_t crc8(const uint8_t *p, int n, uint8_t crc = 0);

// Encode one frame into out (needs len + 5 bytes). Returns the frame size.
int encode(uint8_t type, const uint8_t *payload, int len, uint8_t *out);

struct Frame {
    uint8_t type;
    uint8_t len;
    uint8_t data[MAX_PAYLOAD + 1];  // +1 so callers can NUL-terminate
};

// Byte-at-a-time decoder that resynchronises on garbage.
class Decoder {
public:
    // Feed one byte; returns true when f holds a complete, valid frame.
    bool feed(uint8_t b, Frame &f);
    uint32_t badFrames = 0;
private:
    enum State : uint8_t { S0, S1, TYPE, LEN, DATA, CRC };
    State st = S0;
    uint8_t type = 0, len = 0, pos = 0, crc = 0;
};

}  // namespace proto
