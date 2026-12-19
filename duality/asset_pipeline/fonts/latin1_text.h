// Text as the DS's fonts index it: one Latin-1 byte per character (docs/game-features-plan.md, F9).
// Files are UTF-8 (scenes, strings.csv, ink); the build turns their text into Latin-1, so a
// label's length, layout and reveal count characters as bytes. Characters beyond Latin-1
// (Japanese, curly quotes, emoji) are a build error until the fonts grow past it.
//
// Like markup_baker, it needs only the standard library, so dlstory links it on its own. PC only.
#pragma once

#include <string>

// UTF-8 -> Latin-1. False, with `error` naming the first character it can't keep (and where), if
// the text has a character past U+00FF, a C1 control (U+0080..U+009F) or bytes that aren't UTF-8.
// ASCII, and the markup codes below 0x20, pass through unchanged.
bool latin1FromUtf8(const std::string &utf8, std::string &latin1, std::string &error);

// Latin-1 -> UTF-8 (the editor shows and writes text as UTF-8).
std::string utf8FromLatin1(const std::string &latin1);
