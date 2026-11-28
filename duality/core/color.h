// Colours as the DS stores them: 15 bits, 5 per channel (0..31), as
// 0bbbbbgggggrrrrr.

#pragma once

#include <cstdint>

constexpr uint16_t rgb15(int r, int g, int b)
{
    return uint16_t((r & 31) | ((g & 31) << 5) | ((b & 31) << 10));
}

static_assert(rgb15(31, 0, 0) == 0x001F && rgb15(0, 0, 31) == 0x7C00);

// A colour as a property (PropType::Color; scene files write "#rrggbb", or
// "#rrggbbaa" when not opaque): rgb15 and an alpha. A type of its own, so the
// registry can tell it from a plain integer.
//
// As a tint (Node2D::modulate), colours multiply channel by channel: white leaves
// a colour as it is, alpha 255 is opaque.
struct Color
{
    uint16_t value = 0;  // rgb15
    uint8_t alpha = 255; // 0 transparent .. 255 opaque

    constexpr Color() = default;
    constexpr explicit Color(uint16_t rgb15Value, uint8_t alphaValue = 255) : value(rgb15Value), alpha(alphaValue) {}
    static constexpr Color rgb(int r, int g, int b) { return Color(rgb15(r, g, b)); } // 0..31 each
    static constexpr Color white() { return Color(0x7FFF); }

    constexpr int red() const { return value & 31; }
    constexpr int green() const { return (value >> 5) & 31; }
    constexpr int blue() const { return (value >> 10) & 31; }
    // The alpha as the hardware's blend levels: 0 (invisible) .. 16 (opaque).
    constexpr int opacity16() const { return (alpha * 16 + 127) / 255; }
    // Whether it changes colours as a tint (its rgb isn't white; the alpha doesn't count).
    constexpr bool tints() const { return (value & 0x7FFF) != 0x7FFF; }
    // An rgb15 colour tinted by this one.
    constexpr uint16_t tint(uint16_t c) const
    {
        auto mul = [](int a, int b) { return (a * b + 15) / 31; };
        return rgb15(mul(c & 31, red()), mul((c >> 5) & 31, green()), mul((c >> 10) & 31, blue()));
    }

    bool operator==(const Color &) const = default;
};

// Tints combined: channel by channel, alpha too (a child's modulate under its parent's).
constexpr Color operator*(Color a, Color b)
{
    return Color(b.tint(a.value), uint8_t((a.alpha * b.alpha + 127) / 255));
}

static_assert(Color::white().tint(0x1234) == 0x1234 && (Color::white() * Color(0x1234, 40)) == Color(0x1234, 40));
static_assert(Color(0x7FFF, 255).opacity16() == 16 && Color(0, 128).opacity16() == 8 && Color(0, 0).opacity16() == 0);
