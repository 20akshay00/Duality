// Sprite palette slots (docs/learning/art.html, section 5).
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
// An exclusive slot (a tinted copy, render/2d/palette_tints.h) is never shared: its
// colours change in place (refresh).
//
// What a slot shows is its colours, turned by the texture's palette cycles (animate,
// once per frame), then multiplied by the screen's tint: one upload path for all.
//
// Background images (Background2D, step 6c) work the same way with the 16 extended
// background palettes of a screen (slots 0-15; *Background below).

#pragma once

#include "duality/core/color.h"
#include "duality/platform/display_state.h"
#include "duality/render/textures/texture.h" // PaletteCycle

#include <cstdint>

namespace sprite_palettes {

constexpr int SLOTS = 16;
constexpr int SHARED_SLOT = 0; // extended palette 0: procedural textures (8bpp)
// The shared palette's colours as set (render::setPalette): the source of procedural
// textures' tinted copies and bitmap sprites.
extern uint16_t shared[256];

// A slot for `count` colours (palette entries 1..count; entry 0 is transparent).
// `colors` must stay valid while the slot is in use (it's compared with later
// palettes). Panics if all slots of the format are taken on that screen.
// `cycles`: the texture's palette animation (cycleCount runs), or none.
int acquire(Engine engine, SpriteFormat format, const uint16_t *colors, int count,
            const PaletteCycle *cycles = nullptr, int cycleCount = 0);
void release(Engine engine, SpriteFormat format, int slot);
// A slot of its own, or -1 if none is free (no panic: the caller draws without it).
// `colors` stays the slot's: refresh() uploads them again after they change.
int acquireExclusive(Engine engine, SpriteFormat format, const uint16_t *colors, int count,
                     const PaletteCycle *cycles = nullptr, int cycleCount = 0);
void refresh(Engine engine, SpriteFormat format, int slot);
// Once per frame: the palette cycles at frame `clock` (slots whose colours turned are uploaded).
void animate(uint32_t clock);

int used(Engine engine, SpriteFormat format); // slots in use (8bpp: not counting the shared one)

// One slot as it is now (the PC host's resource monitor): how many textures share
// it, and its colours (entries 1..count; nullptr when free).
struct SlotContents
{
    int users = 0;
    int count = 0;
    const uint16_t *colors = nullptr;
};
SlotContents contents(Engine engine, SpriteFormat format, int slot);
SlotContents contentsBackground(Engine engine, int slot);

// The screen's tint (ScreenEnvironment::tint): every slot's colours are uploaded
// multiplied by it, the shared palette's too. Changing it uploads them all again.
void setScreenTint(Engine engine, Color tint);
Color screenTint(Engine engine);
// The shared palette's entries first.. (render::setPalette): kept in `shared`, uploaded
// to both screens through their tints.
void setShared(int first, const uint16_t *colors, int count);

int acquireBackground(Engine engine, const uint16_t *colors, int count, // up to 255 colours
                      const PaletteCycle *cycles = nullptr, int cycleCount = 0);
void releaseBackground(Engine engine, int slot);
int acquireBackgroundExclusive(Engine engine, const uint16_t *colors, int count, // -1: none free
                               const PaletteCycle *cycles = nullptr, int cycleCount = 0);
void refreshBackground(Engine engine, int slot);
int usedBackground(Engine engine);

} // namespace sprite_palettes
