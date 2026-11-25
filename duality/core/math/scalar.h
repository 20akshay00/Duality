// Small numeric helpers on plain numbers and fx12, usable at compile time.

#pragma once

#include "duality/core/math/fixed.h"

#include <cstdint>

// Integer division rounding towards minus infinity (C++'s / rounds towards zero):
// floorDiv(-1, 8) == -1, where -1 / 8 == 0. `b` must be positive.
constexpr int floorDiv(int a, int b) { return a >= 0 ? a / b : -((b - 1 - a) / b); }

template <class T>
constexpr T squared(T v) { return v * v; }

// 2^x for x in [-10, 0] (fx12): the integer part as a shift, the fraction by a
// quadratic, 2^f ~ 1 + 0.6565 f + 0.3435 f^2 (within 0.3%). For easing curves.
constexpr fx12 pow2Fx(fx12 x)
{
    const int whole = x.raw() >> 12;               // floor (an arithmetic shift)
    const fx12 f = fx12::fromRaw(x.raw() & 0xFFF); // 0 <= f < 1
    const fx12 frac = 1_fx + f * (0.6565_fx + 0.3435_fx * f);
    return whole >= 0 ? frac : fx12::fromRaw(frac.raw() >> -whole);
}
