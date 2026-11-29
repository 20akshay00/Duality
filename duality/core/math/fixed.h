// Fixed-point numbers: fractional values stored in a plain 32-bit integer.
//
// Fixed<F> stores the value x as the integer round(x * 2^F). F is the number
// of fractional bits. Julia equivalent: FixedPointNumbers' Fixed{Int32, F}.
//
// Aliases are named by F (fractional bits); storage is always int32.
//
//   fx12 (= Fixed<12>)  20.12 format: 1.0 is stored as 4096. Range about
//                       +-524288, steps of 1/4096. Everyday numbers: positions,
//                       speeds, sin/cos. Same format as Nintendo SDK's "fx32"
//                       and libnds' "f32" (both named by width, not by F).
//   fx8  (= Fixed<8>)   24.8 format: 1.0 is stored as 256. Used for the sprite
//                       affine matrix entries.
//
// Different F values are different types, so they can't be mixed by accident.
// Converting between them is explicit: fx8(someFx12).

#pragma once

#include "duality/core/math/intrinsics.h" // hw::div64 / hw::div32

#include <compare>
#include <cstdint>

template <int Frac>
class Fixed
{
    static_assert(Frac > 0 && Frac < 31, "Fixed<F>: F must be between 1 and 30");

public:
    static constexpr int FRAC_BITS = Frac;
    static constexpr int32_t ONE = int32_t(1) << Frac;

    // --- Construction ----------------------------------------------------

    constexpr Fixed() = default; // zero

    // From int: implicit, because every int converts exactly (barring overflow).
    // This is what lets you write `x + 1` or `scale = 1`.
    constexpr Fixed(int value) : raw_(value * ONE) {}

    // From a decimal like 1.5: `consteval` means the compiler MUST compute this
    // while compiling. Writing fx12(1.5) bakes in 6144; passing a runtime
    // double is a compile error. So no float maths can sneak onto the CPU.
    consteval Fixed(double value)
        : raw_(int32_t(value * ONE + (value >= 0 ? 0.5 : -0.5))) {}

    // From another precision. Explicit, because fewer bits loses precision.
    template <int OtherFrac>
    explicit constexpr Fixed(Fixed<OtherFrac> other)
    {
        // `if constexpr` picks a branch at compile time, so the other branch
        // (which would shift by a negative amount) is never even compiled.
        if constexpr (OtherFrac > Frac)
            raw_ = other.raw() >> (OtherFrac - Frac);
        else
            raw_ = other.raw() << (Frac - OtherFrac);
    }

    // Build directly from the stored integer, e.g. a hardware 4.12 value.
    static constexpr Fixed fromRaw(int32_t raw)
    {
        Fixed f;
        f.raw_ = raw;
        return f;
    }

    // From a sum of raw products (scale 2^2F, kept in 64 bits), rounded to the nearest step. Dot
    // products and matrix entries shift once per sum instead of once per product, and round rather
    // than floor: a floor biases every entry downwards, so rotations drift smaller over long chains
    // (the geometry engine itself truncates; this is the CPU-side maths).
    static constexpr Fixed fromProductSum(int64_t sum)
    {
        return fromRaw(int32_t((sum + (int64_t(1) << (Frac - 1))) >> Frac));
    }

    // --- Reading the value back -----------------------------------------

    constexpr int32_t raw() const { return raw_; }
    constexpr int toInt() const { return raw_ >> Frac; }                    // floors: -1.5 -> -2
    constexpr int roundToInt() const { return (raw_ + ONE / 2) >> Frac; }
    constexpr int floorToInt() const { return raw_ >> Frac; } // towards minus infinity (C++20: >> of a negative is arithmetic)

    // --- Arithmetic ------------------------------------------------------
    // Each operator is written once as op= and reused by the plain op.

    constexpr Fixed operator-() const { return fromRaw(-raw_); }

    constexpr Fixed &operator+=(Fixed o) { raw_ += o.raw_; return *this; }
    constexpr Fixed &operator-=(Fixed o) { raw_ -= o.raw_; return *this; }

    // (a * 2^F) * (b * 2^F) = ab * 2^2F, so shift one 2^F back out.
    // The product is computed in 64 bits so it can't overflow midway.
    // (The ARM9 does a 32x32 -> 64 multiply in a single instruction.)
    constexpr Fixed &operator*=(Fixed o)
    {
        raw_ = int32_t((int64_t(raw_) * o.raw_) >> Frac);
        return *this;
    }

    // (a * 2^F) / (b * 2^F) = a / b with no 2^F left, so pre-shift the top.
    // The ARM9 has no divide instruction: on the DS, hw::div64 uses the
    // hardware divider (see intrinsics.h).
    constexpr Fixed &operator/=(Fixed o)
    {
        raw_ = hw::div64(int64_t(raw_) << Frac, o.raw_);
        return *this;
    }

    // Multiplying or dividing by a plain int needs no shift at all.
    constexpr Fixed &operator*=(int k) { raw_ *= k; return *this; }
    constexpr Fixed &operator/=(int k) { raw_ = hw::div32(raw_, k); return *this; }

    friend constexpr Fixed operator+(Fixed a, Fixed b) { return a += b; }
    friend constexpr Fixed operator-(Fixed a, Fixed b) { return a -= b; }
    friend constexpr Fixed operator*(Fixed a, Fixed b) { return a *= b; }
    friend constexpr Fixed operator/(Fixed a, Fixed b) { return a /= b; }
    friend constexpr Fixed operator*(Fixed a, int k) { return a *= k; }
    friend constexpr Fixed operator*(int k, Fixed a) { return a *= k; }
    friend constexpr Fixed operator/(Fixed a, int k) { return a /= k; }
    friend constexpr Fixed abs(Fixed v) { return v.raw_ < 0 ? -v : v; } // (std::min / max work as they are)

    // --- Comparison ------------------------------------------------------
    // The "spaceship" operator: one defaulted line gives ==, !=, <, <=, >, >=
    // by comparing raw_ (same F, so comparing the integers is comparing values).
    constexpr auto operator<=>(const Fixed &) const = default;

private:
    int32_t raw_ = 0;
};

using fx12 = Fixed<12>;
using fx8 = Fixed<8>;

// Literals: 1.5_fx and 3_fx are fx12 values, computed at compile time.
consteval fx12 operator""_fx(long double v) { return fx12(double(v)); }
consteval fx12 operator""_fx(unsigned long long v) { return fx12(int(v)); }

// (sinFx / cosFx live in trig.h)
