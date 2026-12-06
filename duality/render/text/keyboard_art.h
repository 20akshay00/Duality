// The on-screen keyboard's picture: its layout and the tiles that draw it
// (docs/learning/keyboard.html, section 2). Used by the Keyboard node (nodes/gui/keyboard.h);
// knows no nodes.
//
// A layout places keys on the 8x8 cell grid of an image (the default: 32 x 12 cells,
// 256 x 96 pixels), each key at least 2 x 2 cells, on three pages (lower case, upper
// case, symbols). The picture is made of tiles in one run of the image tile pool:
//
//   tile 1        the background between keys
//   tiles 2-10    key border pieces: {top, middle, bottom row} x {left, middle, right
//                 column}. Every key is drawn with the same pieces, so they are shared.
//   tiles 11..    the cells under a key's text, per distinct label: a label repeated
//                 on another page (the digits, Space, Del) reuses its tiles.
//
// plan() counts them from the font's glyph boxes alone, before anything is drawn;
// draw() then produces the tiles a key at a time (a 2 KB buffer, no picture in RAM).
//
// Colours are palette entries 1-5 (Colour); the highlight is the same tiles shown
// with a second palette whose key colours are brighter (palette()).

#pragma once

#include "duality/core/color.h"

#include <cstdint>

class Font;

namespace keyboard_art {

constexpr int PAGES = 3;
enum class Page : uint8_t
{
    Lower,
    Upper,
    Symbols,
};

enum class KeyAction : uint8_t
{
    Char,      // types `ch`
    Shift,     // lower -> upper for one letter -> caps lock -> lower
    Symbols,   // to the symbols page and back
    Space,
    Backspace,
    Enter,     // submits
};

// What a key is on one page.
struct KeyFace
{
    KeyAction action;
    char ch;          // KeyAction::Char
    const char *name; // the label of the other actions ("Shift", "Del")
};

struct Key
{
    uint8_t col, row;   // top-left cell, in the image
    uint8_t cols, rows; // size in cells (>= 2 each)
    KeyFace face[PAGES];

    // The text shown on a page; `buffer` holds a one-character label.
    const char *label(int page, char buffer[2]) const;
    bool contains(int c, int r) const { return c >= col && c < col + cols && r >= row && r < row + rows; }
};

constexpr int MAX_KEYS = 48;

struct Layout
{
    const Key *keys;
    int count;
    uint8_t cols, rows; // the image's size in cells
};

const Layout &defaultLayout();

// The key covering a cell, or -1.
int keyAt(const Layout &layout, int col, int row);

// Palette entries (entry 0 is transparent).
enum Colour : uint8_t
{
    BACK = 1,  // between keys
    FACE = 2,  // a key's face
    SHADE = 3, // a key's bottom edge, darker
    INK = 4,   // text
    EDGE = 5,  // the text's outline
};
constexpr int COLOURS = 5;

// The 5 colours for entries 1..5; `highlight`: the key colours 3/8 of the way to white.
void palette(Color back, Color face, Color ink, bool highlight, uint16_t out[COLOURS]);

// Which tile each key's text cells use, and how many tiles there are in all.
struct LabelTilePlan
{
    int tileCount = 0;
    uint16_t firstTextTile[PAGES][MAX_KEYS] = {}; // 1-based; 0: no text cells
    uint32_t textCells[PAGES][MAX_KEYS] = {};     // bit (r * cols + c) for the key's cell (c, r)
    bool drawsText[PAGES][MAX_KEYS] = {};         // the first key with this label: draw() makes its tiles
};

constexpr int BACK_TILE = 1;
constexpr int FIRST_FRAME_TILE = 2; // + rowKind * 3 + columnKind
constexpr int FIRST_TEXT_TILE = 11;

void plan(const Layout &layout, const Font &font, LabelTilePlan &out);

// The tile (1-based, in the keyboard's run) that cell (col, row) of the image shows on a page.
int tileAt(const Layout &layout, const LabelTilePlan &plan, int page, int col, int row);

// Produce every tile: sink(context, first tile (1-based), tiles, count), 64 bytes per
// tile (8bpp, row by row), a few tiles per call.
using TileSink = void (*)(void *context, int firstTile, const uint8_t *tiles, int count);
void draw(const Layout &layout, const Font &font, const LabelTilePlan &plan, TileSink sink, void *context);

} // namespace keyboard_art
