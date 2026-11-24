// Label text: drawing Labels into background layer BG1 (docs/text.html,
// sections 5, 7 and 8). Used by the renderer and by Label itself.
//
// Per screen it keeps:
//   - palettes 0..14, one per distinct (ink, outline) pair, reference-counted;
//     palette entries 3 and 2 are the ink and the outline (Font::INK, Font::EDGE);
//   - the layer's tiles: tile 0 stays blank, the rest are handed out as strips,
//     first fit; a RAM copy of all of them, into which strips are drawn;
//   - the range of tiles drawn since the last frame, which the renderer passes to
//     the platform (DisplayState's labelTiles) to copy in VBlank.
//
// update() is the whole per-frame job for one label: work out its screen and
// layout, redraw its strip if needed, and write its cells into the map.

#pragma once

#include "duality/platform/display_state.h"

class Label;

namespace label_text {

constexpr int PALETTES = 15; // 0..14; 15 is debug text's

// Called by the renderer for each label, in tree order, after the screen's maps
// were cleared. Later labels overwrite earlier ones' cells. Returns true if the
// label's strip was redrawn.
bool update(const Label &label, const ScreenLayout &layout, DisplayState &out);

// Called by the renderer at the end of a frame: tiles drawn since the last call.
void takeUploads(DisplayState &out);

// Frees the label's strip and palette (it left the tree, or is being destroyed).
void release(const Label &label);

int tilesUsed(Screen screen);
int palettesUsed(Screen screen);

} // namespace label_text
