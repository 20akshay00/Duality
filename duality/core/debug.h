// Debug text, shown on a text layer on the bottom screen (DS) or discarded
// (PC tests). For development overlays, not for game UI.

#pragma once

namespace debug {

// printf-style text at a text cell (32 columns x 24 rows on the DS).
void printAt(int row, int col, const char *fmt, ...) __attribute__((format(printf, 3, 4)));

} // namespace debug
