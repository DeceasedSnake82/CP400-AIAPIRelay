#pragma once

namespace ui {
void render();
// Full-screen message used while blocking calls run (e.g. opening the USB port).
void splash(const char *title, const char *line1, const char *line2);
}
