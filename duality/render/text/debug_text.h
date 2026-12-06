// Debug text: debug::printAt (core/debug.h) on background layer BG0 of the
// bottom screen, drawn with font8x8 (third_party/font8x8, public domain).
// Design: docs/learning/text.html, "Ways to draw text", option C1.
//
// The font's printable characters are loaded once as fixed tiles, and each
// character printed is one map entry: tile = character - 32 (so a space is
// tile 0, which is blank), palette DEBUG_PALETTE. Text stays until something
// overwrites it, as with the old libnds console. The renderer copies the map
// into each frame's DisplayState; the platform copies it to VRAM when it changed.

#pragma once

#include "duality/platform/display_state.h"

#include <cstdint>

namespace debug_text {

constexpr int FIRST_CHAR = 32, CHAR_COUNT = 95; // ' ' .. '~'
constexpr int DEBUG_PALETTE = 15;               // background palette used by debug text
constexpr uint16_t INK = 0x7FFF;                // white (rgb15)

// The font as 4-bit tiles: CHAR_COUNT * BG_TILE_BYTES bytes, ink = palette entry 1.
void buildFontTiles(uint8_t *out);

// Upload the font to both screens' debug layer and set the debug palette.
// Called by app::run after platform::init.
void init();
// The font again, after a screen plan change (render/textures/screen_plan_change.h).
void relayout(Engine engine);

// The text printed so far, as map entries.
const BgMap &map();

// Remove all debug text.
void clear();

} // namespace debug_text
