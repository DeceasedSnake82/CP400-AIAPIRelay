#pragma once
#include <stdint.h>
#include "font.h"

// Conversation history: messages in one fixed text arena (oldest dropped when full).
namespace chat {

enum Role : uint8_t { USER = 0, ASSISTANT = 1, NOTE = 2 };

struct Msg {
    Role role;
    bool done;        // assistant: answer finished
    uint32_t start;   // offset in the arena
    uint32_t len;     // bytes received
    uint32_t shown;   // bytes revealed so far (smooth streaming)
    int32_t height;   // cached layout height in px, -1 = dirty
    int32_t hShown;   // shown value the height was computed for
};

constexpr int MAX_MSGS = 96;
constexpr uint32_t ARENA = 48 * 1024;

extern Msg msgs[MAX_MSGS];
extern int count;
extern char *arena;  // ARENA bytes on the heap (the app image must stay under 64 KB)

bool init();  // allocates the arena; false if out of memory
void release();
void clear();
// Adds a message and returns its index.
int add(Role r, const char *text, int len);
// Appends to message i (normally the last). Returns bytes appended.
int append(int i, const char *text, int len);
inline const char *textOf(const Msg &m) { return arena + m.start; }

// Word wrapping. Finds the end of the line starting at pos.
// lineEnd: end of the visible text of the line, returns where the next line starts.
int wrapLine(const Font &f, const char *s, int len, int pos, int maxW, int &lineEnd);
int countLines(const Font &f, const char *s, int len, int maxW);
// Widest line in px (for sizing bubbles).
int maxLineWidth(const Font &f, const char *s, int len, int maxW);

}  // namespace chat
