# Link protocol (version 1)

Byte stream in both directions, the same over USB, serial and TCP (simulator).

```
frame = A5 5A  type  len  payload[len]  crc
crc   = CRC-8 (poly 0x07, init 0, no reflection) over type, len, payload     ("123456789" -> F4)
```

Decoders resync on `A5 5A` and silently drop frames with a bad CRC. Implementations: `calc/proto.cpp`,
`bridge/protocol.py`.

## Calculator → laptop

| type | name | payload |
|---|---|---|
| `H` | hello | `"CPCHAT"`, version (1), 1 if the calculator still shows a conversation else 0. Sent every 1.5 s until the bridge answers |
| `M` | text | part of the user's message (≤ 200 bytes per frame) |
| `S` | send | the message is complete; answer it |
| `N` | new chat | forget the conversation |
| `C` | cancel | stop the answer being generated |
| `P` | ping | keep-alive, every 1.5 s while connected |
| `A` | ack | 2 bytes, big-endian: answer bytes consumed since the last ack |
| `L` | list models | send the model list |
| `O` | choose model | model id (ASCII). Used from the next question; the bridge answers with `h` |

## Laptop → calculator

| type | name | payload |
|---|---|---|
| `h` | hello | model name shown in the header |
| `t` | text | part of the answer (≤ 200 bytes) |
| `e` | end | answer finished. Optional short note ("Stopped") shown under it |
| `x` | error | error text. Also ends the answer |
| `p` | pong | reply to ping |
| `s` | status | short status while waiting ("thinking", "searching the web") |
| `l` | model | one list entry: index, total, flags (bit 0 = in use), model id, `00`, display name (≤ 32 entries) |

## Flow control

The bridge keeps at most `--window` (default 512) answer bytes unacknowledged. The calculator acks what it has
read on every loop pass. If no ack arrives for 3 s, the bridge assumes the bytes arrived and continues.

## Text encoding

Printable ASCII plus `\n`, and single bytes from `0x80` for extra glyphs (π √ ° ² ³ ≤ ≥ ≠ ≈ • × ÷ θ ∞ Δ ± → α β
λ μ σ Σ ∫ … — é € £ ← ↔ ∂ φ ω Ω ε ¹ ⁿ ∈), defined in `bridge/charmap.py`. The calculator font is generated from
the same table. The bridge transliterates everything else (curly quotes, other Greek letters, sub/superscripts)
and drops emoji. It also strips Markdown from the answer as it streams.
