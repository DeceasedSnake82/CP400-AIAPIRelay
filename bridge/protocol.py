"""Link protocol shared with the calculator (calc/proto.h). See docs/PROTOCOL.md.

frame = 0xA5 0x5A type len payload[len] crc8(type, len, payload)
"""
import unicodedata

import charmap

SYNC0, SYNC1 = 0xA5, 0x5A
MAX_PAYLOAD = 255

# calculator -> laptop
C_HELLO, C_TEXT, C_SEND, C_NEW, C_CANCEL, C_PING, C_ACK = b"HMSNCPA"
C_MODELS, C_MODEL = b"LO"   # request the model list / choose a model (payload: model id)
# laptop -> calculator
L_HELLO, L_TEXT, L_END, L_ERROR, L_PONG, L_STATUS = b"htexps"
L_MODEL = b"l"[0]           # one list entry: index, total, flags (1 = current), id, 0, name


def model_entry(index, total, current, model_id, name):
    """Payload of one L_MODEL frame (fits in one frame: ids and names are short)."""
    body = model_id.encode("ascii", "replace")[:63] + b"\0" + to_calc(name)[:40]
    return bytes([index & 255, total & 255, 1 if current else 0]) + body


def crc8(data, crc=0):
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = ((crc << 1) ^ 0x07) & 0xFF if crc & 0x80 else (crc << 1) & 0xFF
    return crc


def encode(ftype, payload=b""):
    payload = bytes(payload[:MAX_PAYLOAD])
    body = bytes([ftype, len(payload)]) + payload
    return bytes([SYNC0, SYNC1]) + body + bytes([crc8(body)])


class Decoder:
    """Streaming decoder; resynchronises on garbage. feed() returns a list of (type, payload)."""

    def __init__(self):
        self.state = 0
        self.buf = bytearray()
        self.need = 0
        self.bad = 0

    def feed(self, data):
        out = []
        for b in data:
            st = self.state
            if st == 0:
                if b == SYNC0:
                    self.state = 1
            elif st == 1:
                self.state = 2 if b == SYNC1 else (1 if b == SYNC0 else 0)
            elif st == 2:  # type
                self.buf = bytearray([b])
                self.state = 3
            elif st == 3:  # len
                self.buf.append(b)
                self.need = b
                self.state = 4 if b else 5
            elif st == 4:  # payload
                self.buf.append(b)
                self.need -= 1
                if self.need == 0:
                    self.state = 5
            else:  # crc
                self.state = 0
                if crc8(self.buf) == b:
                    out.append((self.buf[0], bytes(self.buf[2:])))
                else:
                    self.bad += 1
        return out


def chunk_frames(ftype, data, size=200):
    """Split bytes into frames of at most `size` payload bytes."""
    return [encode(ftype, data[i:i + size]) for i in range(0, len(data), size)] or [encode(ftype, b"")]


# ---------------------------------------------------------------- text conversion

def _char_to_calc(ch, depth=0):
    o = ord(ch)
    if 0x20 <= o < 0x7F or ch == "\n":
        return ch.encode("ascii")
    if ch == "\t":
        return b"  "
    if ch == "\r":
        return b""
    b = charmap.UNI_TO_BYTE.get(ch)
    if b is not None:
        return bytes([b])
    t = charmap.TRANSLIT.get(ch)
    if t is not None:
        return b"".join(_char_to_calc(c, depth + 1) for c in t) if depth < 2 else t.encode("ascii", "replace")
    cat = unicodedata.category(ch)
    if cat in ("So", "Sk", "Cs", "Co", "Cn", "Cf", "Mn", "Me"):
        return b""  # emoji, symbols, combining marks, unassigned
    if cat.startswith("Z"):
        return b" "
    decomposed = unicodedata.normalize("NFKD", ch)
    ascii_part = "".join(c for c in decomposed if 0x20 <= ord(c) < 0x7F)
    if ascii_part:
        return ascii_part.encode("ascii")
    return b"?"


def to_calc(text):
    """Unicode text -> bytes the calculator font can show."""
    return b"".join(_char_to_calc(c) for c in text)


def from_calc(data):
    """Calculator bytes -> unicode text."""
    out = []
    for b in data:
        if b in charmap.BYTE_TO_UNI:
            out.append(charmap.BYTE_TO_UNI[b])
        elif b == 10 or 0x20 <= b < 0x7F:
            out.append(chr(b))
    return "".join(out)


class MarkdownFilter:
    """Streaming filter that strips the Markdown the small screen cannot show.

    Removes **bold** / __bold__ markers, backticks and code fences, heading hashes, and turns
    "- " / "* " list markers into bullets. Text arrives in arbitrary chunks, so characters
    that might start a marker are held back until the next chunk (or flush()).
    """

    def __init__(self):
        self.pending = ""
        self.line_start = True

    def feed(self, text):
        self.pending += text
        out = []
        p = self.pending
        i = 0
        n = len(p)
        while i < n:
            c = p[i]
            if self.line_start:
                # need enough lookahead to decide
                rest = p[i:]
                if len(rest) < 3 and "```".startswith(rest):
                    break  # might be the start of a code fence
                if rest.startswith("```"):
                    j = p.find("\n", i)
                    if j < 0:
                        break  # wait for the end of the fence line
                    i = j + 1
                    continue
                if c == "#":
                    j = i
                    while j < n and p[j] == "#":
                        j += 1
                    if j == n:
                        break
                    if p[j] == " ":
                        i = j + 1
                        self.line_start = False
                        continue
                if c in "-*+" and i + 1 >= n:
                    break
                if c in "-*+" and p[i + 1] == " ":
                    out.append("• ")
                    i += 2
                    self.line_start = False
                    continue
                if c == " ":  # indentation, maybe before a nested list marker
                    j = i
                    while j < n and p[j] == " ":
                        j += 1
                    if j == n or (p[j] in "-*+" and j + 1 >= n):
                        break
                    if p[j] in "-*+" and p[j + 1] == " ":
                        out.append(p[i:j] + "• ")
                        i = j + 2
                        self.line_start = False
                        continue
                self.line_start = False
            if c in "*_":
                if i + 1 >= n:
                    break
                if p[i + 1] == c:
                    i += 2
                    continue
            if c == "`":
                i += 1
                continue
            out.append(c)
            if c == "\n":
                self.line_start = True
            i += 1
        self.pending = p[i:]
        return "".join(out)

    def flush(self):
        rest = self.pending.replace("**", "").replace("__", "").replace("`", "")
        self.pending = ""
        self.line_start = True
        return rest
