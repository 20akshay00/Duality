// Everyday functions on fx12, whole numbers and angles, with Godot's names. All work at compile time.

#pragma once

#include "duality/core/assert.h"
#include "duality/core/math/scalar/fixed.h"

#include <cstdint>

/// @page Maths functions
/// Functions on numbers and angles that scripts use every day. Every script has them without an
/// include.
///
///     position.x = clamp(position.x, 8, 248);             // stay on the screen
///     velocity.x = moveToward(velocity.x, 0, 0.1);        // slow down, and stop at 0 exactly
///     fx12 loudness = remap(distance, 20, 200, 1, 0);     // near is loud, far is silent
///     rotation = rotateToward(rotation, wanted, degrees(3)); // turn 3 degrees a frame, the short way
///
/// They are for fx12; `clamp`, `moveToward`, `sign` and `wrap` also take whole numbers. Angles are in
/// angle units, as `rotation` is: 32768 is a full turn. Vectors have their own `lerp`, `moveToward`
/// and `clamp` (`Vector2`, `Vector3`).

/// `value`, but not below `low` or above `high`.
constexpr fx12 clamp(fx12 value, fx12 low, fx12 high) { return value < low ? low : value > high ? high : value; }
/// The same for whole numbers.
constexpr int clamp(int value, int low, int high) { return value < low ? low : value > high ? high : value; }

/// `from` moved towards `to` by `step`, without going past it. `step` must not be negative.
constexpr fx12 moveToward(fx12 from, fx12 to, fx12 step)
{
    return abs(to - from) <= step ? to : to > from ? from + step : from - step;
}
/// The same for whole numbers.
constexpr int moveToward(int from, int to, int step)
{
    return to > from ? (to - from <= step ? to : from + step) : (from - to <= step ? to : from - step);
}

/// The number `weight` of the way from `from` to `to`: 0 gives `from`, 1 gives `to`, 0.5 the middle.
constexpr fx12 lerp(fx12 from, fx12 to, fx12 weight) { return from + (to - from) * weight; }

/// How far `value` is on the way from `from` to `to`, the reverse of `lerp`: 0 at `from`, 1 at `to`,
/// and less or more outside them. `from` and `to` must differ.
constexpr fx12 inverseLerp(fx12 from, fx12 to, fx12 value)
{
    DL_ASSERT(from != to, "inverseLerp: from and to are the same number");
    return (value - from) / (to - from);
}

/// `value` carried from one range to another: `remap(health, 0, 20, 0, 100)` turns 5 of 20 into 25.
/// The result leaves the second range if `value` is outside the first; `clamp` it if it must not.
constexpr fx12 remap(fx12 value, fx12 fromLow, fx12 fromHigh, fx12 toLow, fx12 toHigh)
{
    DL_ASSERT(fromLow != fromHigh, "remap: the first range is empty");
    // One division at the end: value's place in the range, rounded first, would be off by up to
    // (toHigh - toLow) / 4096.
    const int64_t product = int64_t((value - fromLow).raw()) * (toHigh - toLow).raw();
    return toLow + fx12::fromRaw(hw::div64(product, (fromHigh - fromLow).raw()));
}

/// 0 up to `from`, 1 from `to` on, and in between a curve that starts and ends gently.
constexpr fx12 smoothstep(fx12 from, fx12 to, fx12 value)
{
    const fx12 t = clamp(inverseLerp(from, to, value), 0, 1);
    return t * t * (3 - t * 2);
}

/// -1 for a negative number, 0 for 0 and 1 for a positive one.
constexpr int sign(fx12 value) { return value > 0 ? 1 : value < 0 ? -1 : 0; }
/// The same for a whole number.
constexpr int sign(int value) { return value > 0 ? 1 : value < 0 ? -1 : 0; }

/// `value` brought into the range from `low` up to but not including `high`, by going round:
/// `wrap(x, 0, 256)` brings what leaves the screen on the right back in on the left.
constexpr int wrap(int value, int low, int high)
{
    DL_ASSERT(high > low, "wrap: high must be above low");
    const int rest = (value - low) % (high - low);
    return rest < 0 ? rest + high : rest + low;
}
/// The same for an fx12.
constexpr fx12 wrap(fx12 value, fx12 low, fx12 high)
{
    return fx12::fromRaw(wrap(int(value.raw()), int(low.raw()), int(high.raw())));
}

/// An angle in degrees as angle units: `degrees(90)` is 8192.
constexpr int degrees(fx12 value)
{
    // 32768 / 360 units a degree, and 4096 raw a degree: raw * 8 / 360 is raw / 45, rounded.
    return (value.raw() + (value.raw() < 0 ? -22 : 22)) / 45;
}

/// The turn from one angle to another, the short way round: -16384 to 16383, positive clockwise in 2D.
constexpr int angleDifference(int from, int to)
{
    // Unsigned, so that angles which grew for many turns wrap round.
    const int turn = int((uint32_t(to) - uint32_t(from)) & 32767);
    return turn < 16384 ? turn : turn - 32768;
}

/// The angle `weight` of the way from `from` to `to`, the short way round.
constexpr int lerpAngle(int from, int to, fx12 weight)
{
    return from + int((int64_t(angleDifference(from, to)) * weight.raw()) >> fx12::FRAC_BITS);
}

/// `from` turned towards `to` by `step` angle units, the short way round, without going past it.
constexpr int rotateToward(int from, int to, int step)
{
    return from + moveToward(0, angleDifference(from, to), step);
}
