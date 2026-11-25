// Debugging aids, for development, not for game UI:
//   printAt  text on a text layer of the bottom screen (DS, PC host; discarded in tests)
//   log      a line to the developer's console: the PC host's terminal; on the DS,
//            the emulator's log (melonDS, no$gba: the no$gba debug port)

#pragma once

namespace debug {

// printf-style text at a text cell (32 columns x 24 rows on the DS).
void printAt(int row, int col, const char *fmt, ...) __attribute__((format(printf, 3, 4)));

// printf-style, one line (the newline is added; at most 255 characters). Costs a
// formatted print: keep it out of every-frame code in builds you measure.
void log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

} // namespace debug
