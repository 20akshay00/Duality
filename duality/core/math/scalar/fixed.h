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

#include "duality/core/math/scalar/intrinsics.h" // hw::div64 / hw::div32

#include <compare>
#include <cstdint>

/// @page fx12
/// The number type of game code: a fixed-point number with 12 fractional bits, in place of
/// `float`.
///
/// An fx12 holds a value in steps of 1/4096 (about 0.00024), from about -524288 to +524288. It
/// is stored in a 32-bit integer (1.0 is 4096), so it computes as fast as an int on the DS,
/// which has no floating-point hardware, and gives the same results on the DS and the PC.
/// Positions, speeds and scales are fx12.
///
///     fx12 speed = 1.5;           // a decimal written in the code: converted while compiling
///     fx12 gravity = 0.25_fx;     // the same, as a literal
///     fx12 x = 10;                // from an int
///     x += speed * 2;             // + - * / with fx12 and int
///     int column = x.toInt() / 8; // back to an int
///     fx12 d = abs(x - 100);      // abs; std::min and std::max work too
///
/// Arithmetic: `+ - * /` between two fx12, and `* /` with an int, with their `+= -= *= /=`
/// forms; comparisons `== != < <= > >=`. A decimal can only be written as a constant in the code:
/// a `double` computed while the game runs doesn't convert (a compile error), so no slow float
/// maths reaches the DS. Keep results within the range: beyond it they are wrong. Sine and cosine:
/// `sinFx` / `cosFx`.

template <int Frac>
class Fixed
{
    static_assert(Frac > 0 && Frac < 31, "Fixed<F>: F must be between 1 and 30");

public:
    static constexpr int FRAC_BITS = Frac;
    static constexpr int32_t ONE = int32_t(1) << Frac;

    // --- Construction ----------------------------------------------------

    /// Zero.
    constexpr Fixed() = default;

    // Implicit, because every int converts exactly (barring overflow).
    /// From an int, exactly: `fx12 x = 3;`, `x + 1`.
    constexpr Fixed(int value) : raw_(value * ONE) {}

    // `consteval` means the compiler MUST compute this while compiling. Writing fx12(1.5)
    // bakes in 6144. So no float maths can sneak onto the CPU.
    /// From a decimal written in the code, `fx12 x = 1.5;`, rounded to the nearest step.
    ///
    /// Only a constant: a double computed while the game runs is a compile error.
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

    // e.g. a hardware 4.12 value.
    /// The number whose stored integer is `raw` (value x 4096 for an fx12): fromRaw(2048) is 0.5.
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

    /// The stored integer: the value x 4096 for an fx12.
    constexpr int32_t raw() const { return raw_; }
    /// The value as an int, rounded down: 1.5 gives 1, -1.5 gives -2.
    constexpr int toInt() const { return raw_ >> Frac; }
    /// The value as an int, rounded to the nearest (halves up): 1.5 gives 2, -1.5 gives -1.
    constexpr int roundToInt() const { return (raw_ + ONE / 2) >> Frac; }
    /// The value as an int, rounded down (towards minus infinity), as toInt().
    constexpr int floorToInt() const { return raw_ >> Frac; } // (C++20: >> of a negative is arithmetic)

    // --- Arithmetic ------------------------------------------------------
    // Each operator is written once as op= and reused by the plain op.

    /// The negated value.
    constexpr Fixed operator-() const { return fromRaw(-raw_); }

    /// Adds `o`.
    constexpr Fixed &operator+=(Fixed o) { raw_ += o.raw_; return *this; }
    /// Subtracts `o`.
    constexpr Fixed &operator-=(Fixed o) { raw_ -= o.raw_; return *this; }

    // (a * 2^F) * (b * 2^F) = ab * 2^2F, so shift one 2^F back out.
    // The product is computed in 64 bits so it can't overflow midway.
    // (The ARM9 does a 32x32 -> 64 multiply in a single instruction.)
    /// Multiplies by `o`, rounding down to a step.
    constexpr Fixed &operator*=(Fixed o)
    {
        raw_ = int32_t((int64_t(raw_) * o.raw_) >> Frac);
        return *this;
    }

    // (a * 2^F) / (b * 2^F) = a / b with no 2^F left, so pre-shift the top.
    // The ARM9 has no divide instruction: on the DS, hw::div64 uses the
    // hardware divider (see intrinsics.h).
    /// Divides by `o`, rounding towards zero. `o` must not be zero.
    constexpr Fixed &operator/=(Fixed o)
    {
        raw_ = hw::div64(int64_t(raw_) << Frac, o.raw_);
        return *this;
    }

    // Multiplying or dividing by a plain int needs no shift at all.
    /// Multiplies by an int, exactly.
    constexpr Fixed &operator*=(int k) { raw_ *= k; return *this; }
    /// Divides by an int, rounding towards zero.
    constexpr Fixed &operator/=(int k) { raw_ = hw::div32(raw_, k); return *this; }

    /// The sum.
    friend constexpr Fixed operator+(Fixed a, Fixed b) { return a += b; }
    /// The difference.
    friend constexpr Fixed operator-(Fixed a, Fixed b) { return a -= b; }
    /// The product, rounded down to a step.
    friend constexpr Fixed operator*(Fixed a, Fixed b) { return a *= b; }
    /// The quotient, rounded towards zero.
    friend constexpr Fixed operator/(Fixed a, Fixed b) { return a /= b; }
    /// The product with an int, exact.
    friend constexpr Fixed operator*(Fixed a, int k) { return a *= k; }
    /// The product with an int, exact.
    friend constexpr Fixed operator*(int k, Fixed a) { return a *= k; }
    /// The quotient by an int, rounded towards zero.
    friend constexpr Fixed operator/(Fixed a, int k) { return a /= k; }
    /// The absolute value. (std::min and std::max work on fx12 as they are.)
    friend constexpr Fixed abs(Fixed v) { return v.raw_ < 0 ? -v : v; }

    // --- Comparison ------------------------------------------------------
    // The "spaceship" operator: one defaulted line gives ==, !=, <, <=, >, >=
    // by comparing raw_ (same F, so comparing the integers is comparing values).
    /// Compares two numbers: gives `== != < <= > >=`.
    constexpr auto operator<=>(const Fixed &) const = default;

private:
    int32_t raw_ = 0;
};

/// A fixed-point number with 12 fractional bits (Fixed<12>): steps of 1/4096, range about
/// +-524288.
using fx12 = Fixed<12>;
using fx8 = Fixed<8>;

// Literals: computed at compile time.
/// A decimal literal as an fx12: `1.5_fx`.
consteval fx12 operator""_fx(long double v) { return fx12(double(v)); }
/// An integer literal as an fx12: `3_fx`.
consteval fx12 operator""_fx(unsigned long long v) { return fx12(int(v)); }

// (sinFx / cosFx live in trig.h)
