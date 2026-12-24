// Label text: drawing a line or a box of text into background layer BG1 (docs/learning/text.html,
// sections 5, 7 and 8). It knows no nodes: the renderer passes each Label's text,
// font, colours and position as a TextBox, and the Label keeps the TileStrip (how it
// is drawn now) for it.
//
// Per screen it keeps:
//   - palettes 0..14, one per distinct (ink, outline, markup colours) set, reference-counted;
//     palette entries 3 and 2 are the ink and the outline (Font::INK, Font::EDGE), 4 on the
//     markup colours of a RichTextLabel (up to DL_MARKUP_COLORS);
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
#include "duality/render/text/text_lines.h" // Align

#include <cstdint>

class Font;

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
    int wrapWidth = 0;          // pixels; 0: lines break only at '\n'
    // A RichTextLabel's (nullptr for a Label): where its layout is kept, worked out again when the
    // strip is `changed`. The text then has markup codes (markup_codes.h) and may be revealed.
    text_lines::TextLines *lines = nullptr;
    int lineSpacing = 0;        // pixels added between lines
    int visibleCount = -1;      // the characters shown (markup_codes.h's isShownCharacter); -1: all
    Color markupTint = Color::white(); // the node's modulate, for the markup colours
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
    int8_t offsetX = 0, offsetY = 0;      // the text's position (its first line's top) within the strip's first cell row
    int16_t minX = 0, width = 0;          // the text's measured pixel extent (pen at 0)
    // How far the text's glyphs reach above its first line's top and below its last line's
    // bottom (accented capitals, cedillas): the strip makes room for them. 0 for ASCII text.
    int8_t rise = 0, drop = 0;
    bool changed = true;                  // text or font changed since drawn (colours are the palette's)
    uint8_t lineCount = 1;                // lines the text was laid out in
    bool breaks = false;                  // the text has a '\n'
    int16_t laidWidth = 0;                // the wrap width and alignment it was laid out with
    Align laidAlign = Align::Left;
    bool cutLogged = false;               // said once that lines were left out
    uint16_t drawnCount = 0;              // rich text: the characters drawn so far (a reveal adds the rest)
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

// The shown characters numbered [from, to) of a laid-out text into 4bpp tiles, `cols` x `rows` of them row
// by row (a strip's, or a sprite's: the same order), ORed over what is there. The first line's pen starts
// at penX + lines.penX[0], its top at `top`. The tile rows drawn into: [firstRow, endRow), empty if none.
struct DrawnRows
{
    int first, end;
};
DrawnRows drawLines(const char *text, const Font &font, const text_lines::TextLines &lines, uint32_t *tiles, int cols,
                    int rows, int penX, int top, int from, int to);

// How far the text's glyphs reach above a line's top and below its bottom (TileStrip's rise and drop).
void measureOverhang(const char *text, const Font &font, int8_t &rise, int8_t &drop);

// The screen's tint (ScreenEnvironment::tint): the label palettes are uploaded through it;
// a new one uploads them again.
void setScreenTint(Engine engine, Color tint);

// Every tile in use uploaded again with the next frame's uploads, after a screen plan change
// (render/textures/screen_plan_change.h). The palettes aren't in VRAM: they stay.
void relayout(Engine engine);

int tilesUsed(Engine engine);
int palettesUsed(Engine engine);

} // namespace label_text
