// Tests for the logo drawn from its shape (editor/widgets/editor_logo.h).

#include "editor/widgets/editor_logo.h"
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
    // Pixel art on a 32 x 32 grid: no pixel partly covered, and each 2 x 2 block one colour.
    bool hard = true, blocks = true;
    for (int y = 0; y < SIZE; y++)
        for (int x = 0; x < SIZE; x++)
        {
            const Pixel p = at(logo, SIZE, x, y), q = at(logo, SIZE, x & ~1, y & ~1);
            hard = hard && (p.a == 0 || p.a == 255);
            blocks = blocks && p.r == q.r && p.g == q.g && p.b == q.b && p.a == q.a;
        }
    CHECK(hard && blocks);
}

TEST(editor_logo_cells_are_whole_pixels_at_every_icon_size)
{
    // Windows' icon sizes (tools/logo_icon): 48 is 24 cells of 2 pixels, 40 is 20 of 2, 20 is 20 of 1.
    for (int size : {16, 20, 24, 32, 40, 48, 64, 256})
    {
        const std::vector<uint8_t> logo = editor_logo::render(size);
        CHECK(logo.size() == size_t(size) * size * 4);
        bool hard = true;
        for (size_t i = 3; i < logo.size(); i += 4)
            hard = hard && (logo[i] == 0 || logo[i] == 255);
        CHECK(hard);
    }
    const std::vector<uint8_t> big = editor_logo::render(256); // 32 cells of 8 pixels
    CHECK(at(big, 256, 128, 128).r == at(big, 256, 135, 135).r && at(big, 256, 128, 128).a == at(big, 256, 135, 135).a);
}
