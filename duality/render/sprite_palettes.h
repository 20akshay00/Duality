// Sprite palette slots (docs/art.html, section 5).
//
// Each imported texture has its own palette. While a texture is shown on a
// screen, its palette occupies one of that screen's slots:
//   4bpp textures: the 16 palettes of 16 colours in the normal sprite palette
//                  memory, slots 0-15;
//   8bpp textures: the 16 extended palettes of 256 colours, slots 1-15. Slot 0 is
//                  the shared palette of procedural textures (render::setPalette).
// Slots are reference-counted, like the label palettes: the first texture with a
// given palette takes a free slot and uploads the colours; textures with exactly
// the same colours share it; the slot is free again when the last one is released.
//
// Background images (Background2D, step 6c) work the same way with the 16 extended
// background palettes of a screen (slots 0-15; *Background below).

#pragma once

#include "duality/platform/display_state.h"

#include <cstdint>

namespace sprite_palettes {

constexpr int SLOTS = 16;
constexpr int SHARED_SLOT = 0; // extended palette 0: procedural textures (8bpp)

// A slot for `count` colours (palette entries 1..count; entry 0 is transparent).
// `colors` must stay valid while the slot is in use (it's compared with later
// palettes). Panics if all slots of the format are taken on that screen.
int acquire(Screen screen, SpriteFormat format, const uint16_t *colors, int count);
void release(Screen screen, SpriteFormat format, int slot);

int used(Screen screen, SpriteFormat format); // slots in use (8bpp: not counting the shared one)

// One slot as it is now (the PC host's resource monitor): how many textures share
// it, and its colours (entries 1..count; nullptr when free).
struct SlotContents
{
    int users = 0;
    int count = 0;
    const uint16_t *colors = nullptr;
};
SlotContents contents(Screen screen, SpriteFormat format, int slot);
SlotContents contentsBackground(Screen screen, int slot);

int acquireBackground(Screen screen, const uint16_t *colors, int count); // up to 255 colours
void releaseBackground(Screen screen, int slot);
int usedBackground(Screen screen);

} // namespace sprite_palettes
