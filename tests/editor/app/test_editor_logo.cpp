// Tests for the logo drawn from its shape (editor/app/editor_logo.h).

#include "editor/app/editor_logo.h"
#include "tests/check.h"

#include <cstdint>
#include <vector>

namespace {

struct Pixel
{
    uint8_t r, g, b, a;
};

Pixel at(const std::vector<uint8_t> &image, int size, int x, int y)
{
    const uint8_t *p = &image[(size_t(y) * size_t(size) + size_t(x)) * 4];
    return {p[0], p[1], p[2], p[3]};
}

bool pink(Pixel p) { return p.a == 255 && p.r == 231 && p.g == 140 && p.b == 179; }
bool cyan(Pixel p) { return p.a == 255 && p.r == 110 && p.g == 195 && p.b == 207; }

} // namespace

TEST(editor_logo_is_a_rounded_square_yin_yang)
{
    constexpr int SIZE = 64; // one pixel per unit of the shape's 64 x 64 box
    const std::vector<uint8_t> logo = editor_logo::render(SIZE);
    CHECK(logo.size() == size_t(SIZE) * SIZE * 4);
    // Outside the rounded square: clear; the corners are rounded.
    CHECK(at(logo, SIZE, 0, 0).a == 0 && at(logo, SIZE, 63, 63).a == 0);
    CHECK(at(logo, SIZE, 4, 4).a == 0);
    // Turned 35 degrees: cyan on the left, pink on the right, each with an eye of the other.
    CHECK(cyan(at(logo, SIZE, 8, 40)) && pink(at(logo, SIZE, 56, 24)));
    CHECK(pink(at(logo, SIZE, 18, 22)) && cyan(at(logo, SIZE, 46, 42)));
    // Edges are smooth: some pixel is partly covered.
    bool partial = false;
    for (int x = 0; x < SIZE; x++)
        partial = partial || (at(logo, SIZE, x, 3).a > 0 && at(logo, SIZE, x, 3).a < 255);
    CHECK(partial);
}
