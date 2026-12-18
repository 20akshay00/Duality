// The bitmap palette: the colours of 256-colour bitmaps (a Bitmap layer: screen plan, bitmap
// Background2D, CanvasTexture; docs/learning/screen-plan.html). A bitmap layer's pixels are entries of
// the screen's normal background palette, which the text also uses: each label palette p
// (0..14) its entries 16p+2 and 16p+3 (outline, ink) and, from 16p+4, one per markup colour
// (DL_MARKUP_COLORS), the debug text 241, and entry 0 is the
// backdrop. The other entries (ENTRIES: 224 with no markup colours) are the bitmaps', shared by every bitmap on both screens:
// the same entry is the same colour on both, so a bitmap's pixels are the same bytes wherever
// it's shown.
//
// Colours are reference-counted: a bitmap acquires an entry per colour it uses (the same
// colour shares the entry) and releases them when it's done. Each screen's entries are
// uploaded through that screen's tint (ScreenEnvironment::tint).

#pragma once

#include "duality/core/color.h"
#include "duality/core/memory/engine_limits.h"
#include "duality/platform/display_state.h"

#include <cstdint>

namespace bitmap_palette {

constexpr int ENTRIES = 224 - 15 * DL_MARKUP_COLORS; // free for bitmaps

// The entry showing `rgb15`, taken if it's new (0 if all ENTRIES are in use: transparent).
uint8_t acquire(uint16_t rgb15);
void release(uint8_t entry);
bool reserved(int entry);     // the backdrop's or the text's
int used();                   // entries in use
uint16_t colour(uint8_t entry); // what an entry shows (before the screen's tint)
// The screen's tint: its entries uploaded again through it (render/2d/screen_effects.h).
void setScreenTint(Engine engine, Color tint);

} // namespace bitmap_palette
