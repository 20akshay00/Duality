// Label text: drawing a line of text into background layer BG1 (docs/learning/text.html,
// sections 5, 7 and 8). It knows no nodes: the renderer passes each Label's text,
// font, colours and position as a TextBox, and the Label keeps the TileStrip (how it
// is drawn now) for it.
//
// Per screen it keeps:
//   - palettes 0..14, one per distinct (ink, outline) pair, reference-counted;
//     palette entries 3 and 2 are the ink and the outline (Font::INK, Font::EDGE);
//   - the layer's tiles: tile 0 stays blank, the rest are handed out as strips,
//     first fit; a RAM copy of all of them, into which strips are drawn;
//   - the range of tiles drawn since the last frame, which the renderer passes to
//     the platform (DisplayState's labelTiles) to copy in VBlank.
//
// update() is the whole per-frame job for one text: work out its screen and
// layout, redraw its strip if needed, and write its cells into the map.

#pragma once

#include "duality/core/color.h"
#include "duality/platform/display_state.h"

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

namespace label_text {

constexpr int PALETTES = 15; // 0..14; 15 is debug text's

// What to draw.
struct TextBox
{
    const char *text = "";
    const Font *font = nullptr; // nullptr: the default font
    Color ink, edge;
    Align align = Align::Left;
    int x = 0, y = 0;       // world pixels: the left / centre / right end (align), top
    bool visible = true;
    const char *name = "";  // for messages
};

// How a text is drawn now: its strip of tiles and palette. Its owner (a Label)
// keeps it; update() redraws the strip when the text, font, colours, screen or
// position within a cell change.
struct TileStrip
{
    int8_t screen = -1;   // -1: nothing allocated
    int8_t palette = -1;
    uint16_t firstTile = 0, capacity = 0; // the strip's tiles
    uint8_t cols = 0, rows = 0;
    int8_t offsetX = 0, offsetY = 0;      // the text's position within its first cell
    int16_t minX = 0, width = 0;          // the text's measured pixel extent (pen at 0)
    bool changed = true;                  // text or font changed since drawn (colours are the palette's)
};

// Called by the renderer for each label, in tree order, after the screen's maps
// were cleared. Later labels overwrite earlier ones' cells. Returns true if the
// strip was redrawn.
bool update(const TextBox &box, TileStrip &strip, const ScreenLayout &layout, DisplayState &out);

// Called by the renderer after building a tree: the tiles drawn since the last call, for the
// engines in `screens` (the tree's). The other engines' uploads are another tree's: left alone.
void takeUploads(DisplayState &out, Screens screens = Screens::Both);

// Frees the strip's tiles and palette (its label left the tree, or is being destroyed).
void release(TileStrip &strip);

// The screen's tint (ScreenEnvironment::tint): the label palettes are uploaded through it;
// a new one uploads them again.
void setScreenTint(Engine engine, Color tint);

// Every tile in use uploaded again with the next frame's uploads, after a screen plan change
// (render/textures/screen_plan_change.h). The palettes aren't in VRAM: they stay.
void relayout(Engine engine);

int tilesUsed(Engine engine);
int palettesUsed(Engine engine);

} // namespace label_text
