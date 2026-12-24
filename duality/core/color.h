// Colours as the DS stores them: 15 bits, 5 per channel (0..31), as
// 0bbbbbgggggrrrrr.

#pragma once

#include "duality/core/math/scalar/intrinsics.h"

#include <cstdint>

constexpr uint16_t rgb15(int r, int g, int b)
{
    return uint16_t((r & 31) | ((g & 31) << 5) | ((b & 31) << 10));
}

static_assert(rgb15(31, 0, 0) == 0x001F && rgb15(0, 0, 31) == 0x7C00);

// n / 31 and n / 255 as a multiplication and a shift: the ARM9 has no divide instruction, and a library
// division costs as much as a Node2D's whole transform. Exact over the ranges a tint reaches (checked in
// core/tests.cpp): n up to 62 * 62 + 15 for 31, up to 255 * 255 + 127 for 255.
constexpr int div31(int n) { return int((uint32_t(n) * 4229u) >> 17); }
constexpr int div255(int n) { return int((uint32_t(n) * 32897u) >> 23); }

// A colour as a property (PropType::Color; scene files write "#rrggbb", or
// "#rrggbbaa" when not opaque): rgb15 and an alpha. A type of its own, so the
// registry can tell it from a plain integer.
//
// As a tint (Node2D::modulate), colours multiply channel by channel: white leaves
// a colour as it is, alpha 255 is opaque.
//
// Overbright: a tint may go past white, up to 2 per channel (scene files: "#ffffff+808080", the
// part above 1 after the +). `value` holds the part up to 1, `boost` the part above (rgb15, 31 =
// +1). Hardware sprites can't brighten (the boost is ignored there); a sprite drawn as a quad on
// the 3D screen adds the boost as a flat colour (docs/learning/3d.html, section 5g).
struct Color
{
    uint16_t value = 0;  // rgb15
    uint8_t alpha = 255; // 0 transparent .. 255 opaque
    uint16_t boost = 0;  // rgb15: the part of each channel above 1 (0 for a plain colour)

    constexpr Color() = default;
    constexpr explicit Color(uint16_t rgb15Value, uint8_t alphaValue = 255, uint16_t boostValue = 0)
        : value(rgb15Value), alpha(alphaValue), boost(uint16_t(boostValue & 0x7FFF))
    {
    }
    static constexpr Color rgb(int r, int g, int b) { return Color(rgb15(r, g, b)); } // 0..31 each
    static constexpr Color white() { return Color(0x7FFF); }

    constexpr int red() const { return value & 31; }
    constexpr int green() const { return (value >> 5) & 31; }
    constexpr int blue() const { return (value >> 10) & 31; }
    // The alpha as the hardware's blend levels: 0 (invisible) .. 16 (opaque).
    constexpr int opacity16() const { return div255(alpha * 16 + 127); }
    // Whether it changes colours as a tint (its rgb isn't white, or it brightens; the alpha doesn't count).
    constexpr bool tints() const { return (value & 0x7FFF) != 0x7FFF || boost != 0; }
    constexpr bool brightens() const { return boost != 0; }
    // A channel (0 red, 1 green, 2 blue) as a whole: 0..62, 31 = 1.
    constexpr int total(int channel) const
    {
        return ((value >> (5 * channel)) & 31) + ((boost >> (5 * channel)) & 31);
    }
    // From three totals (0..62 each, clamped): the part up to 31 in value, the rest in boost.
    static constexpr Color fromTotals(int r, int g, int b, uint8_t alphaValue)
    {
        auto low = [](int t) { return t < 0 ? 0 : t > 31 ? 31 : t; };
        auto high = [](int t) { return t <= 31 ? 0 : t > 62 ? 31 : t - 31; };
        return Color(rgb15(low(r), low(g), low(b)), alphaValue, rgb15(high(r), high(g), high(b)));
    }
    // An rgb15 colour tinted by this one.
    constexpr uint16_t tint(uint16_t c) const
    {
        auto mul = [](int a, int b) { return div31(a * b + 15); };
        return rgb15(mul(c & 31, red()), mul((c >> 5) & 31, green()), mul((c >> 10) & 31, blue()));
    }

    bool operator==(const Color &) const = default;
};

// Tints combined: channel by channel, alpha too (a child's modulate under its parent's). Two plain colours
// (no boost), one of them opaque white, give the other unchanged, as the sums below would: most nodes'
// modulate is white, and this runs for every Node2D each frame. (A boosted colour is not taken as is:
// the sums move its value's part above 1 into the boost.)
DL_HOT_HELPER constexpr Color operator*(Color a, Color b)
{
    if (!a.boost && !b.boost && a.value <= 0x7FFF && b.value <= 0x7FFF)
    {
        if (b == Color::white())
            return a;
        if (a == Color::white())
            return b;
    }
    const uint8_t alpha = uint8_t(div255(a.alpha * b.alpha + 127));
    if (!a.boost && !b.boost)
        return Color(b.tint(a.value), alpha);
    auto mul = [&](int channel) { return div31(a.total(channel) * b.total(channel) + 15); };
    return Color::fromTotals(mul(0), mul(1), mul(2), alpha);
}
static_assert((Color(0x7FFF, 255, 0x7FFF) * Color(rgb15(16, 16, 16))) == Color(0x7FFF, 255, rgb15(1, 1, 1)));

static_assert(Color::white().tint(0x1234) == 0x1234 && (Color::white() * Color(0x1234, 40)) == Color(0x1234, 40));
static_assert(Color(0x7FFF, 255).opacity16() == 16 && Color(0, 128).opacity16() == 8 && Color(0, 0).opacity16() == 0);
