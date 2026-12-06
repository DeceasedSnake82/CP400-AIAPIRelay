// Unit tests for the SDK-free parts: protocol, chat store, word wrap, keyboard layout.
#include <stdio.h>
#include <string.h>

#include <sdk/os/lcd.h>

#include "../chat.h"
#include "../font.h"
#include "../gfx.h"
#include "../keyboard.h"
#include "../proto.h"

static uint16_t vram[320 * 528];
extern "C" {
static uint16_t *getv() { return vram; }
uint16_t *(*_FP_LCD_GetVRAMAddress)() = getv;
}

static int fails = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } \
    } while (0)

static void testProto() {
    uint8_t buf[300];
    const char *msg = "hello, calculator";
    int n = proto::encode(proto::L_TEXT, (const uint8_t *)msg, (int)strlen(msg), buf);
    CHECK(n == (int)strlen(msg) + 5);
    // known CRC-8/0x07 vector: "123456789" -> 0xF4
    CHECK(proto::crc8((const uint8_t *)"123456789", 9) == 0xF4);

    proto::Decoder d;
    proto::Frame f;
    // garbage, a stray sync byte, then two frames back to back
    uint8_t stream[700];
    int k = 0;
    const uint8_t junk[] = {0x00, 0xA5, 0x11, 0x5A, 0xA5, 0xA5};
    for (uint8_t b : junk) stream[k++] = b;
    for (int i = 0; i < n; ++i) stream[k++] = buf[i];
    k += proto::encode(proto::L_END, nullptr, 0, stream + k);
    int got = 0;
    for (int i = 0; i < k; ++i)
        if (d.feed(stream[i], f)) {
            if (got == 0) CHECK(f.type == proto::L_TEXT && f.len == strlen(msg) && strcmp((char *)f.data, msg) == 0);
            if (got == 1) CHECK(f.type == proto::L_END && f.len == 0);
            ++got;
        }
    CHECK(got == 2);
    // corrupted frame is rejected, next good frame still decodes
    buf[6] ^= 0x40;
    int bad = 0;
    for (int i = 0; i < n; ++i) bad += d.feed(buf[i], f);
    CHECK(bad == 0);
    CHECK(d.badFrames == 1);
    n = proto::encode(proto::L_PONG, nullptr, 0, buf);
    int ok = 0;
    for (int i = 0; i < n; ++i) ok += d.feed(buf[i], f);
    CHECK(ok == 1 && f.type == proto::L_PONG);
    // max payload
    uint8_t big[255];
    for (int i = 0; i < 255; ++i) big[i] = (uint8_t)i;
    n = proto::encode('t', big, 255, buf);
    ok = 0;
    for (int i = 0; i < n; ++i) ok += d.feed(buf[i], f);
    CHECK(ok == 1 && f.len == 255 && f.data[254] == 254);
}

static void testWrap() {
    const char *t = "The quick brown fox jumps over the lazy dog and keeps running far away";
    int len = (int)strlen(t);
    int lines = chat::countLines(font_body, t, len, 120);
    CHECK(lines >= 4);
    // every line fits and no characters are lost except the break spaces
    int pos = 0, end, total = 0, n = 0;
    while (pos < len) {
        int start = pos;
        pos = chat::wrapLine(font_body, t, len, pos, 120, end);
        CHECK(gfx::textWidth(font_body, t + start, end - start) <= 120);
        CHECK(end >= start && pos > start);
        total += end - start;
        ++n;
    }
    CHECK(n == lines);
    CHECK(total >= len - lines);
    // a long word is hard-broken
    const char *w = "Supercalifragilisticexpialidocious_and_more_and_more";
    CHECK(chat::countLines(font_body, w, (int)strlen(w), 80) >= 3);
    // newlines
    CHECK(chat::countLines(font_body, "a\nb\n\nc", 6, 200) == 4);
    CHECK(chat::countLines(font_body, "a\n", 2, 200) == 2);
    CHECK(chat::countLines(font_body, "", 0, 200) == 1);
}

static void testArena() {
    chat::clear();
    char block[1000];
    memset(block, 'x', sizeof(block));
    for (int i = 0; i < 200; ++i) {
        int m = chat::add(i % 2 ? chat::ASSISTANT : chat::USER, block, 1000);
        CHECK(m == chat::count - 1);
    }
    CHECK(chat::count <= chat::MAX_MSGS);
    // arena consistent: messages contiguous and in order
    uint32_t off = 0;
    for (int i = 0; i < chat::count; ++i) {
        CHECK(chat::msgs[i].start == off);
        off += chat::msgs[i].len;
    }
    CHECK(off <= chat::ARENA);
    // a streaming reply that grows past the arena drops old messages but keeps going
    int r = chat::add(chat::ASSISTANT, "", 0);
    int appended = 0;
    for (int i = 0; i < 120; ++i) appended += chat::append(chat::count - 1, block, 1000);
    CHECK(appended > 40000);
    CHECK(chat::msgs[chat::count - 1].role == chat::ASSISTANT);
    (void)r;
}

static void testKeyboard() {
    kb::Key keys[kb::MAX_KEYS];
    for (int l = 0; l < 3; ++l) {
        kb::layer = (kb::Layer)l;
        int n = kb::layout(528 - kb::HEIGHT, keys);
        CHECK(n > 30 && n <= kb::MAX_KEYS);
        for (int i = 0; i < n; ++i) {
            CHECK(keys[i].x >= 0 && keys[i].x + keys[i].w <= 320);
            CHECK(keys[i].y >= 528 - kb::HEIGHT && keys[i].y + keys[i].h <= 528);
            CHECK(kb::hit(keys, n, keys[i].x + keys[i].w / 2, keys[i].y + keys[i].h / 2) == i);
            for (int j = i + 1; j < n; ++j) {
                bool overlap = keys[i].x < keys[j].x + keys[j].w && keys[j].x < keys[i].x + keys[i].w &&
                               keys[i].y < keys[j].y + keys[j].h && keys[j].y < keys[i].y + keys[i].h;
                CHECK(!overlap);
            }
        }
    }
    kb::layer = kb::LETTERS;
}

static void testFont() {
    // every glyph that should have ink has some, and widths are sane
    const Font *fonts[] = {&font_body, &font_bold, &font_key, &font_small, &font_title};
    for (const Font *f : fonts) {
        bool asciiOnly = f == &font_title || f == &font_bold;
        CHECK(f->count == (asciiOnly ? 95 : 95 + 40));
        for (int c = 0x21; c < 0x7F; ++c) {
            const Glyph &g = glyphFor(*f, (uint8_t)c);
            CHECK(g.w > 0 && g.h > 0 && g.adv > 0 && g.adv < 40);
            CHECK(g.yo >= -4 && g.yo + g.h <= f->lineHeight + 4);
        }
        if (!asciiOnly) CHECK(glyphFor(*f, 0x80).w > 0);  // pi
        else CHECK(&glyphFor(*f, 0x80) == &glyphFor(*f, '?'));
        // last glyph's bitmap is in range (unpacked data is consistent)
        const Glyph &last = f->glyphs[f->count - 1];
        CHECK(last.off + ((last.w + 1) / 2) * last.h > 0);
    }
}

int main() {
    gfx::init();
    CHECK(fonts::init());
    CHECK(fonts::rawHashOk());
    CHECK(chat::init());
    testProto();
    testWrap();
    testArena();
    testKeyboard();
    testFont();
    if (fails) { printf("%d check(s) failed\n", fails); return 1; }
    printf("all core tests passed\n");
    return 0;
}
