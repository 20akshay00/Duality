// Window masks for the iris and wipe transitions (docs/learning/transitions.html, section 5):
// per line, the spans that windows 0 and 1 hide, computed from a shape in world
// space. Display maths only: the transition (nodes/tree/transition.h) decides how far
// it has closed, these say which pixels that is.

#pragma once

#include "duality/platform/display_state.h"

#include <cstdint>

// Where a wipe's mask comes in from.
enum class Side : uint8_t
{
    Left,
    Right,
    Top,    // of the top screen: across both screens, in world space
    Bottom, // of the bottom screen
};

namespace window_mask {

constexpr int CLOSED = 256; // `closed` runs from 0 (open) to CLOSED (the screen hidden)

// A circle around a world point, its radius shrinking linearly from the farthest
// corner of either screen (closed 0) to nothing (CLOSED); the rest is masked.
void iris(int centreX, int centreY, int closed, Engine engine, const ScreenLayout &layout, WindowMask &out);

// A straight edge from one side: Left / Right across each screen, Top / Bottom
// across both screens and the gap.
void wipe(Side from, int closed, Engine engine, const ScreenLayout &layout, WindowMask &out);

// What a picture moved by (dx, dy) pixels uncovers: the lines above or below it, the
// columns left or right of it (a slide).
void uncovered(int dx, int dy, int lines, WindowMask &out);

} // namespace window_mask
