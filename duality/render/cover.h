// Covers for the iris and wipe transitions (docs/transitions.html, section 5):
// per line, the runs that windows 0 and 1 cover, computed from a shape in world
// space. Display maths only: the transition (nodes/tree/transition.h) decides how far
// to cover, these say which pixels that is.

#pragma once

#include "duality/platform/display_state.h"

#include <cstdint>

// Where a wipe's cover comes in from.
enum class Side : uint8_t
{
    Left,
    Right,
    Top,    // of the top screen: across both screens, in world space
    Bottom, // of the bottom screen
};

namespace cover {

constexpr int FULL = 256; // `covered` runs from 0 (open) to FULL (covered)

// A circle around a world point, its radius shrinking linearly from the farthest
// corner of either screen (covered 0) to nothing (FULL); the rest is covered.
void iris(int centreX, int centreY, int covered, Screen screen, const ScreenLayout &layout, CoverTable &out);

// A straight edge from one side: Left / Right across each screen, Top / Bottom
// across both screens and the gap.
void wipe(Side from, int covered, Screen screen, const ScreenLayout &layout, CoverTable &out);

} // namespace cover
