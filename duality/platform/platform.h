// The platform interface: everything the engine needs from the hardware.
//
// Declared once here, implemented per platform (platform/nds/*.cpp for the
// DS; tests/host_platform.cpp for the PC tests; later a PC host). The build
// compiles exactly one implementation, so these are plain function calls with
// no virtual dispatch.

#pragma once

#include "duality/core/input.h"
#include "duality/platform/display_state.h"

#include <cstdint>

namespace platform {

// Set up both screens for 2D sprites, plus a debug text layer on the bottom
// screen. Called once by app::run before the scene enters the tree.
void init();

const ScreenLayout &screenLayout();

void pollInput(input::RawInput &raw);

// Sprite graphics. `pixels` is 8bpp (one palette index per byte) already in
// the hardware's tiled order (8x8 tiles, row-major, one tile after another);
// width and height must be a legal sprite size. Panics if VRAM is full.
TileHandle uploadTiles(Screen screen, const uint8_t *pixels, int width, int height);
void freeTiles(Screen screen, TileHandle tiles);

// Sprite palette entries (256-colour palette per screen; entry 0 is transparent).
void setSpritePalette(Screen screen, int first, const uint16_t *colors, int count);
// The colour shown where nothing is drawn.
void setBackdrop(Screen screen, uint16_t color);

// How much of the current frame has elapsed, in percent. Meaningful below 100.
int frameTimePercent();

// A free-running high-resolution clock, for measuring how long code takes:
//     uint32_t t0 = platform::ticks();  ...  uint32_t us = platform::ticksToMicros(platform::ticks() - t0);
// It wraps around; differences are still right (unsigned arithmetic) for
// intervals up to about 2 minutes on the DS (33.5 MHz) and 4 seconds on the PC (1 GHz).
uint32_t ticks();
uint32_t ticksToMicros(uint32_t ticks);

// Write `state` into the hardware's RAM copies, wait for the start of the
// next VBlank, then copy them into the hardware.
void present(const DisplayState &state);

} // namespace platform
