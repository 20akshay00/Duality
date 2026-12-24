// Text lines: where a label's text breaks into lines. A RichTextLabel's are worked out once when its
// text, font or width change, before any of it is revealed, so a word never jumps to the next line
// halfway through its reveal (docs/dialogue-plan.md, D2). A Label's are worked out when it is drawn and
// not kept: it has no reveal.
//
// A line breaks at '\n', and, when the text has a width, before a word that would pass it (at the
// space before it; a word longer than the width breaks where it reaches the edge). Markup codes
// (markup_codes.h) take no room. Each line is aligned on its own: within the width, or about the
// position when there is no width.
#pragma once

#include <cstdint>

class Font;

// Where a text sits relative to its position.
/// Where a line of text sits relative to its position.
enum class Align : uint8_t
{
    /// The position is the text's left end.
    Left,
    /// The position is the text's middle.
    Center,
    /// The position is the text's right end.
    Right,
};

namespace text_lines {

constexpr int MAX_LINES = 16; // 16 lines of a 12-pixel font fill a screen
constexpr int MAX_INKS = 12;  // markup colours a palette could hold (DL_MARKUP_COLORS is at most this)

struct TextLines
{
    uint16_t start[MAX_LINES] = {}; // each line's first byte in the text
    int16_t penX[MAX_LINES] = {};   // where its pen starts, relative to the position's x (alignment)
    uint8_t count = 0;
    uint16_t end = 0;               // the byte after the last line's text
    bool cut = false;               // the text has more than MAX_LINES lines: the rest is left out
    int16_t lineHeight = 0;         // the font's, plus the spacing
    int16_t minX = 0, width = 0;    // the ink's extent, relative to the position's x
    uint16_t inks[MAX_INKS] = {};   // the markup colours (rgb15), in order of first use
    uint8_t inkCount = 0;
};

// Lays the text out. `wrapWidth` 0: lines break only at '\n'. Lines past MAX_LINES are left out
// (TextLines::cut). More than `maxInks` distinct markup colours stops the game with a message naming
// `name`; IGNORE_INKS leaves the colours out of the layout.
constexpr int IGNORE_INKS = -1;
void layOut(const char *text, const Font &font, int wrapWidth, Align align, int lineSpacing, int maxInks,
            TextLines &out, const char *name);

// A markup colour's place in out.inks (0 for the first); -1 if it isn't there.
int inkIndex(const TextLines &lines, uint16_t rgb15);

} // namespace text_lines
