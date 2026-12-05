// Debugging aids, for development, not for game UI:
//   printAt  text on a text layer of the bottom screen (DS, PC host; discarded in tests)
//   log      a line to the developer's console: the PC host's terminal; on the DS,
//            the emulator's log (melonDS, no$gba: the no$gba debug port)

#pragma once

/// @page Debug
/// Aids for development: text on the screen, lines in a log, and checks that stop the game.
///
/// For text the player reads, use Label nodes; printAt is for development only.
///
/// Checks (macros, from `duality/core/assert.h`): they stop the game with a crash screen
/// showing the message, the file and the line.
///
///     DL_ASSERT(lives >= 0, "lives went negative: %d", lives); // stops if the condition is false
///     DL_PANIC("no level %d", n);                                // stops unconditionally
///
/// The message is printf-style. In a `constexpr` function evaluated while compiling, a
/// failing DL_ASSERT is a compile error.

namespace debug {

/// Writes printf-style text at a text cell of the bottom screen: row 0-23, column 0-31.
///
///     debug::printAt(0, 0, "score %5d", score);
///
/// Discarded in tests.
void printAt(int row, int col, const char *fmt, ...) __attribute__((format(printf, 3, 4)));

/// Writes one printf-style line to the developer's log (the newline is added; at most 255
/// characters).
///
/// The log is the PC host's terminal; on the DS, the emulator's log (melonDS, no$gba); on a DSi
/// running a build sent over Wi-Fi, the editor's Output. It costs a formatted print: keep it out
/// of every-frame code in builds you measure.
void log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// For the platform layer, not games: a function that also receives every log line (without its
// newline), e.g. the DSi's Wi-Fi link in debug builds. nullptr removes it.
using LineSink = void (*)(const char *line, int length);
void setLineSink(LineSink sink);

} // namespace debug
