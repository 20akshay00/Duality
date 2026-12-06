// Easing curves in fixed point (Godot's TransitionType and EaseType), used by
// tweens (nodes/tree/tween.h). Everything is fx12, so the DS and the PC get
// the same values.

#pragma once

#include "duality/core/math/scalar/fixed.h"

#include <cstdint>

// The curve's shape.
enum class Trans : uint8_t
{
    Linear,
    Sine,
    Quad,
    Cubic,
    Back,    // overshoots a little
    Bounce,
    Elastic, // overshoots and rings
};

// Which end the curve applies to.
enum class Ease : uint8_t
{
    In,    // slow start
    Out,   // slow end
    InOut, // slow at both ends
    OutIn,
};

// The curve at t in [0, 1]: exactly 0 at 0 and 1 at 1 (Back and Elastic go
// beyond in between). Outside [0, 1], clamped.
fx12 easeValue(Trans trans, Ease ease, fx12 t);
