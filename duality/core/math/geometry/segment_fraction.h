// A place along a segment as a fraction with 30 bits, for geometry2d and geometry3d: an fx12's 12 bits
// would put the point up to 1/8 pixel off on a segment of 500 pixels.

#pragma once

#include "duality/core/math/scalar/fixed.h"

#include <cstdint>

namespace segment_fraction {

constexpr int BITS = 30;
constexpr int32_t ONE = int32_t(1) << BITS;

// num / den clamped to 0..1 (den > 0).
constexpr int32_t of(int64_t num, int64_t den)
{
    if (num <= 0)
        return 0;
    if (num >= den)
        return ONE;
    while (den > INT32_MAX) // the divider takes a 32-bit denominator
        num >>= 1, den >>= 1;
    return hw::div64(num << BITS, int32_t(den));
}

// The coordinate `t` of the way along `length` from `start`, rounded to the nearest step.
constexpr fx12 along(fx12 start, fx12 length, int32_t t)
{
    return start + fx12::fromRaw(int32_t((int64_t(length.raw()) * t + ONE / 2) >> BITS));
}

} // namespace segment_fraction
