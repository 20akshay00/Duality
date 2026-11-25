// Sine and cosine in fixed point, from a lookup table built at compile time.
//
// Angles are binary radians: 32768 = one full turn (so 8192 = 90 degrees),
// clockwise on screen. Results are fx12.
//
// Method: a table of sin(x) for x in [0, 90 degrees] at 257 evenly spaced
// points (every 32 angle units), with linear interpolation in between; the
// other three quadrants follow by symmetry. Interpolation error is about
// h^2/8 ~ 5e-6, far below fx12's resolution of 1/4096 ~ 2.4e-4.
//
// The table is our own (not libnds' sinLerp), so the DS and the PC compute
// bit-identical results, and it works at compile time.

#pragma once

#include "duality/core/math/fixed.h"

#include <cstdint>

namespace detail {

constexpr int QUARTER_TURN = 8192;
constexpr int SIN_STEPS = 256;                       // table intervals per quarter turn
constexpr int SIN_STEP = QUARTER_TURN / SIN_STEPS;   // 32 angle units per interval

// Taylor series for sin(x), x in [0, pi/2]. Doubles are fine here: this only
// ever runs inside the compiler, while building the table.
constexpr double sinTaylor(double x)
{
    double term = x, sum = x;
    for (int n = 1; n < 12; n++)
    {
        term *= -x * x / double((2 * n) * (2 * n + 1));
        sum += term;
    }
    return sum;
}

struct SinTable
{
    int16_t value[SIN_STEPS + 1]; // fx12 raw values: 4096 = 1.0
};

consteval SinTable makeSinTable()
{
    constexpr double HALF_PI = 1.57079632679489661923;
    SinTable table{};
    for (int i = 0; i <= SIN_STEPS; i++)
        table.value[i] = int16_t(sinTaylor(HALF_PI * i / SIN_STEPS) * 4096.0 + 0.5);
    return table;
}

inline constexpr SinTable SIN_TABLE = makeSinTable(); // 514 bytes, in ROM

} // namespace detail

constexpr fx12 sinFx(int angle)
{
    using namespace detail;
    angle &= 4 * QUARTER_TURN - 1;            // reduce to one turn: [0, 32768)
    int quadrant = angle / QUARTER_TURN;      // 0..3
    int a = angle % QUARTER_TURN;             // position within the quadrant
    if (quadrant & 1)
        a = QUARTER_TURN - a;                 // quadrants 1 and 3 run backwards

    int index = a / SIN_STEP;
    int frac = a % SIN_STEP;
    int value = SIN_TABLE.value[index];
    if (frac != 0)                            // (index < SIN_STEPS whenever frac != 0)
        value += (SIN_TABLE.value[index + 1] - value) * frac / SIN_STEP;

    return fx12::fromRaw(quadrant >= 2 ? -value : value); // lower half is negative
}

constexpr fx12 cosFx(int angle) { return sinFx(angle + detail::QUARTER_TURN); }

// sin of an angle given in turns (fx12; 1 = a full turn), wrapping.
constexpr fx12 sinTurns(fx12 turns) { return sinFx(int(int64_t(turns.raw()) * 32768 / 4096) & 0x7FFF); }
