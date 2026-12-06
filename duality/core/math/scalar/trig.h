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

#include "duality/core/math/scalar/fixed.h"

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

// --- Inverse trig ------------------------------------------------------------
//
// atan2Fx(y, x) is the angle of the point (x, y) in binary radians, in [-16384, 16384]
// (-180..180 degrees). Method: fold the point into the first octant (0 <= y <= x), so the ratio
// t = y / x lies in [0, 1]; look atan(t) up in a 257-entry table (built at compile time) with linear
// interpolation; unfold. Within one binary radian (0.011 degrees) of the exact angle.

namespace detail {

constexpr int ATAN_STEPS = 256;

// sqrt by Newton's method, for the compile-time table only.
constexpr double sqrtNewton(double v)
{
    double r = v > 1 ? v : 1;
    for (int i = 0; i < 60; i++)
        r = 0.5 * (r + v / r);
    return r;
}

// atan(t) for t in [0, 1]: halve the angle once, atan(t) = 2 atan(t / (1 + sqrt(1 + t^2))), so the
// series' argument is at most 0.414 and 40 terms are exact to double precision.
constexpr double atanSeries(double t)
{
    double u = t / (1 + sqrtNewton(1 + t * t));
    double term = u, sum = u;
    for (int n = 1; n < 40; n++)
    {
        term *= -u * u;
        sum += term / double(2 * n + 1);
    }
    return 2 * sum;
}

struct AtanTable
{
    int16_t value[ATAN_STEPS + 1]; // atan(i / 256) in binary radians: 4096 = 45 degrees
};

consteval AtanTable makeAtanTable()
{
    constexpr double TURN_PER_RADIAN = 32768.0 / 6.28318530717958647692;
    AtanTable table{};
    for (int i = 0; i <= ATAN_STEPS; i++)
        table.value[i] = int16_t(atanSeries(double(i) / ATAN_STEPS) * TURN_PER_RADIAN + 0.5);
    return table;
}

inline constexpr AtanTable ATAN_TABLE = makeAtanTable(); // 514 bytes, in ROM

// atan(num / den) for 0 <= num <= den, den > 0: the ratio in 16 fractional bits, then the table.
constexpr int atanOctant(int64_t num, int64_t den)
{
    const int64_t ratio = hw::div64by64(num << 16, den); // 0..65536
    const int index = int(ratio >> 8), frac = int(ratio & 255);
    int value = ATAN_TABLE.value[index];
    if (frac != 0)
        value += ((ATAN_TABLE.value[index + 1] - value) * frac + 128) >> 8;
    return value;
}

} // namespace detail

// The angle of the point (x, y), binary radians in [-16384, 16384]; atan2Fx(0, 0) is 0.
constexpr int atan2Fx(fx12 y, fx12 x)
{
    using namespace detail;
    const int64_t ax = x.raw() < 0 ? -int64_t(x.raw()) : x.raw();
    const int64_t ay = y.raw() < 0 ? -int64_t(y.raw()) : y.raw();
    if (ax == 0 && ay == 0)
        return 0;
    // First quadrant angle in [0, 8192]: below the diagonal from the table, above it by symmetry.
    int angle = ay <= ax ? atanOctant(ay, ax) : QUARTER_TURN - atanOctant(ax, ay);
    if (x.raw() < 0)
        angle = 2 * QUARTER_TURN - angle; // left half
    return y.raw() < 0 ? -angle : angle;
}

// asin and acos of a value in [-1, 1] (clamped), binary radians: asin in [-8192, 8192], acos in
// [0, 16384]. Both by atan2 with the other side sqrt(1 - v^2).
constexpr fx12 sqrtOneMinusSquare(fx12 v)
{
    const int64_t r = v.raw() < -4096 ? -4096 : v.raw() > 4096 ? 4096 : v.raw();
    return fx12::fromRaw(int32_t(hw::sqrt64(uint64_t((int64_t(4096) * 4096) - r * r)))); // scale 2^24 -> 2^12
}

constexpr int asinFx(fx12 v)
{
    const fx12 clamped = v > 1 ? fx12(1) : v < -1 ? fx12(-1) : v;
    return atan2Fx(clamped, sqrtOneMinusSquare(clamped));
}

constexpr int acosFx(fx12 v)
{
    const fx12 clamped = v > 1 ? fx12(1) : v < -1 ? fx12(-1) : v;
    return atan2Fx(sqrtOneMinusSquare(clamped), clamped);
}
