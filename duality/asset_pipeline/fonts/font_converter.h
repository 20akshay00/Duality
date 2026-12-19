// The font converter: BDF bitmap fonts -> Font data compiled into the game. PC only.
// Design: docs/learning/text.html, section 6. Run by dlscene (tools/dlscene) during the build.
//
// A font is declared by a small JSON file; its name is the file's name:
//
//     // fonts/ark12.font.json
//     { "source": "../third_party/ark-pixel-font/ark-pixel-12px-proportional-latin.bdf",
//       "style": "outline" }                         // "plain", "shadow" or "outline"
//
// "source" is relative to the .font.json file. BDF (Glyph Bitmap Distribution
// Format) is plain text: per glyph an ENCODING (the character code), DWIDTH
// (the advance), BBX (width, height, x and y offset of the bitmap from the pen
// on the baseline, y up) and BITMAP (one hex row per line, leftmost pixel in
// the top bit). Characters 32..255 are kept: printable ASCII and Latin-1's letters (the build
// writes text as one Latin-1 byte per character, docs/game-features-plan.md, F9); 127..159 are
// control codes and become '?'.
//
// Baking: the line's height covers the tallest and deepest ASCII glyphs; accented capitals and
// cedillas reach past it (a glyph's y may be negative), and the labels' strips make room for them;
// each glyph becomes a 2-bit image (Font::INK = 3, Font::EDGE = 2) with the outline
// (8 neighbours of every ink pixel) or the shadow (ink moved 1 right and 1
// down) drawn under the ink, so drawing at run time is a plain copy.

#pragma once

#include "duality/asset_pipeline/project/generated_cpp.h"
#include "duality/render/text/font.h"

#include <string>
#include <vector>

enum class FontStyle
{
    Plain,
    Shadow,
    Outline,
};

struct BdfGlyph
{
    int advance = 0;
    int width = 0, height = 0, xOffset = 0, yOffset = 0;
    std::vector<std::vector<bool>> rows; // [height][width]
};

constexpr int FONT_FIRST_CHAR = 32, FONT_CHAR_COUNT = 224; // characters 32..255
constexpr int FONT_ASCII_COUNT = 95;                         // 32..126: the line's height comes from these

struct BdfFont
{
    BdfGlyph glyphs[FONT_CHAR_COUNT];
    bool present[FONT_CHAR_COUNT] = {};
};

struct BakedFont
{
    std::string name;
    int lineHeight = 0;
    std::vector<FontGlyph> glyphs; // characters 32..255
    std::vector<uint8_t> pixels;
};

// Parses BDF text, keeping characters 32..255. Problems go to `errors`.
bool parseBdf(const std::string &text, BdfFont &out, std::vector<std::string> &errors);

// Bakes a parsed font in a style. Characters the font lacks become its '?'
// (an error if '?' is missing too).
bool bakeFont(const BdfFont &bdf, FontStyle style, const std::string &name, BakedFont &out,
              std::vector<std::string> &errors);

// Reads a .font.json file and the BDF it names, and bakes it.
bool convertFontFile(const std::string &fontJsonPath, BakedFont &out, std::vector<std::string> &errors);

// C++ source defining the font as a global Font (for the generated fonts.cpp).
std::string fontToCpp(const BakedFont &font);

// The font run: the .font.json files into the generated fonts.cpp, one global Font each; the
// fonts' names go into `names`, for the scenes. Two fonts of one name are an error.
GeneratedCpp makeFontsCpp(const std::vector<std::string> &fontJsonPaths, std::vector<std::string> &names);
