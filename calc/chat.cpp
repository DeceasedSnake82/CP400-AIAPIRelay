#include "chat.h"
#include "gfx.h"
#include "mem.h"

namespace chat {

Msg msgs[MAX_MSGS];
int count = 0;
char *arena = nullptr;
static uint32_t used = 0;

bool init() {
    if (!arena) arena = (char *)memAlloc(ARENA);
    used = 0;
    count = 0;
    return arena != nullptr;
}

void release() {
    memFree(arena);
    arena = nullptr;
    used = 0;
    count = 0;
}

void clear() {
    count = 0;
    used = 0;
}

static void copyBytes(char *d, const char *s, uint32_t n) {
    for (uint32_t i = 0; i < n; ++i) d[i] = s[i];
}

// Drop the oldest message to make room. Returns false if nothing can be dropped.
static bool dropOldest() {
    if (count <= 1) return false;
    uint32_t cut = msgs[1].start;
    for (uint32_t i = cut; i < used; ++i) arena[i - cut] = arena[i];
    used -= cut;
    for (int i = 1; i < count; ++i) {
        msgs[i - 1] = msgs[i];
        msgs[i - 1].start -= cut;
    }
    --count;
    return true;
}

int add(Role r, const char *text, int len) {
    if (len < 0) len = 0;
    if ((uint32_t)len > ARENA / 2) len = ARENA / 2;
    while ((count >= MAX_MSGS || used + len > ARENA) && dropOldest()) {}
    if (count >= MAX_MSGS) return count - 1;  // cannot happen after dropOldest, defensive
    Msg &m = msgs[count];
    m.role = r;
    m.done = r != ASSISTANT;
    m.start = used;
    m.len = 0;
    m.shown = 0;
    m.height = -1;
    m.hShown = -1;
    ++count;
    append(count - 1, text, len);
    if (r != ASSISTANT) msgs[count - 1].shown = msgs[count - 1].len;
    return count - 1;
}

int append(int i, const char *text, int len) {
    if (i < 0 || i >= count || len <= 0) return 0;
    // Only the last message can grow (it sits at the end of the arena).
    if (i != count - 1) return 0;
    while (used + len > ARENA) {
        if (!dropOldest()) break;
        --i;
    }
    if (used + len > ARENA) len = (int)(ARENA - used);
    if (len <= 0) return 0;
    copyBytes(arena + used, text, (uint32_t)len);
    used += len;
    msgs[i].len += len;
    msgs[i].height = -1;
    return len;
}

int wrapLine(const Font &f, const char *s, int len, int pos, int maxW, int &lineEnd) {
    int w = 0;
    int lastSpace = -1;
    int i = pos;
    while (i < len) {
        uint8_t c = (uint8_t)s[i];
        if (c == '\n') {
            lineEnd = i;
            return i + 1;
        }
        int cw = glyphFor(f, c).adv;
        if (w + cw > maxW && i > pos) {
            if (c == ' ') {  // break at this space, swallow it
                lineEnd = i;
                return i + 1;
            }
            if (lastSpace > pos) {
                lineEnd = lastSpace;
                return lastSpace + 1;
            }
            lineEnd = i;  // a single long word: hard break
            return i;
        }
        if (c == ' ') lastSpace = i;
        w += cw;
        ++i;
    }
    lineEnd = len;
    return len;
}

int countLines(const Font &f, const char *s, int len, int maxW) {
    if (len <= 0) return 1;
    int n = 0, pos = 0, e;
    while (pos < len) {
        pos = wrapLine(f, s, len, pos, maxW, e);
        ++n;
    }
    if (s[len - 1] == '\n') ++n;  // trailing newline opens an empty line
    return n;
}

int maxLineWidth(const Font &f, const char *s, int len, int maxW) {
    int best = 0, pos = 0, e;
    while (pos < len) {
        int start = pos;
        pos = wrapLine(f, s, len, pos, maxW, e);
        int w = gfx::textWidth(f, s + start, e - start);
        if (w > best) best = w;
    }
    return best;
}

}  // namespace chat
