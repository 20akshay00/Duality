// F2 in the PC host: the collision shapes drawn over the game, in screen pixels: every collision
// object (green; yellow while overlapping) and the tile collision shapes of tile map layers in
// view (blue). PC only.

#pragma once

#include <cstdint>

// Over the two pictures (screens[0] the main engine's), each tree's own physics world.
void drawCollisionShapes(uint32_t *screens[2]);
