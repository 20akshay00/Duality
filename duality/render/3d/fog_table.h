// Fog in metres -> the DS's fog registers (docs/learning/3d.html, section 5h).
//
// The hardware fogs each pixel by its depth (15 bits: the 24-bit depth buffer's top bits; z or w
// by the frame's depth mode), not its distance. GBATEK:
//     FogDepthBoundary[n] = FOG_OFFSET + FOG_STEP * (n + 1),   n = 0..31
//     FOG_STEP = 0x400 >> FOG_SHIFT                              (DISP3DCNT bits 8-11)
// Below boundary 0 a pixel gets density[0], beyond boundary 31 density[31], between two
// boundaries the densities are interpolated. Density 0..127 (127 counts as 128, full fog):
//     colour = (fogColour * density + colour * (128 - density)) / 128   (alpha too)
//
// z isn't linear in distance (most of its range is close to the camera), so the table is filled
// by distance: each boundary's depth is turned back into a distance, and its density is how far
// that distance is between `begin` and `end` (0 before, full after). Fog then grows evenly in
// metres with either depth mode.
//
// All integer maths (PC and DS alike), worked out when the settings change, not per frame.

#pragma once

#include "duality/core/math/scalar/fixed.h"

#include <cstdint>

// How the frame's depth is stored: what a depth value means as a distance from the camera.
struct DepthRange
{
    bool wBuffer = false;      // depth is w (the distance itself) rather than z / w
    bool orthographic = false; // the camera's projection (z linear in distance)
    fx12 zNear = fx12(1) / 10, zFar = 100;
};

struct FogRegisters
{
    uint16_t offset = 0; // FOG_OFFSET (15 bits)
    uint8_t shift = 0;   // FOG_SHIFT (0..10)
    uint8_t density[32] = {}; // FOG_TABLE (0..127)
};

namespace fog_table {

constexpr int DEPTH_MAX = 0x7FFF;

// The 15-bit depth of a point `distance` metres in front of the camera (clamped to 0..0x7FFF).
int32_t depthAt(fx12 distance, const DepthRange &range);
// The distance, in metres, a 15-bit depth stands for (the inverse of depthAt).
fx12 distanceAt(int32_t depth, const DepthRange &range);

// The registers for fog from `begin` metres (none nearer) to `end` (full beyond).
FogRegisters fogFor(fx12 begin, fx12 end, const DepthRange &range);
// fogFor, remembered: its 32 entries cost about 100 64-bit divisions, and the inputs change only when the
// environment's fog or the camera's range does. Keeps the last two (two screens may alternate). Valid
// until the next call.
const FogRegisters &fogForCached(fx12 begin, fx12 end, const DepthRange &range);

} // namespace fog_table
