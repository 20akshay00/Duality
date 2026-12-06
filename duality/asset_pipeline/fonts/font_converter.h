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
// the top bit). Only printable ASCII (32..126) is kept for now.
//
// Baking: the line's height covers the tallest and deepest of those glyphs;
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

struct BdfFont
{
    BdfGlyph glyphs[95]; // characters 32..126
    bool present[95] = {};
};

struct BakedFont
{
    std::string name;
    int lineHeight = 0;
    std::vector<FontGlyph> glyphs; // characters 32..126
    std::vector<uint8_t> pixels;
};

// Parses BDF text, keeping characters 32..126. Problems go to `errors`.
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
