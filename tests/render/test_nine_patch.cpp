// Nine-patch pieces (render/textures/nine_patch.h): every piece a hardware sprite size, and a box
// of any size covered exactly, each pixel by one piece.

#include "duality/render/textures/nine_patch.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"

#include <vector>

namespace {

const int MARGINS[3] = {8, 16, 32};

NinePatchData patchWith(int l, int t, int r, int b)
{
    NinePatchData patch{uint8_t(l), uint8_t(t), uint8_t(r), uint8_t(b), 0, {}};
    for (int i = 0; i < NINE_PATCH_PIECES; i++)
    {
        int w, h;
        nine_patch::pieceSize(i, l, t, r, b, w, h);
        patch.pieces[i] = {uint8_t(w), uint8_t(h), 0};
    }
    return patch;
}

} // namespace

TEST(nine_patch_pieces_are_hardware_sprite_sizes)
{
    for (int l : MARGINS)
        for (int t : MARGINS)
            for (int r : MARGINS)
                for (int b : MARGINS)
                    for (int i = 0; i < NINE_PATCH_PIECES; i++)
                    {
                        int w, h;
                        nine_patch::pieceSize(i, l, t, r, b, w, h);
                        CHECK((w == 0 && h == 0) || Texture::isLegalSize(w, h));
                    }
    int w, h;
    nine_patch::pieceSize(nine_patch::pieceIndex(NinePatchStrip::Top, 0), 8, 16, 8, 8, w, h);
    CHECK(w == 0); // 64x16 is no sprite size: the top edge's longest piece is 32
    nine_patch::pieceSize(nine_patch::pieceIndex(NinePatchStrip::Left, 0), 32, 8, 8, 8, w, h);
    CHECK(w == 32 && h == 64);
}

TEST(nine_patch_covers_a_box_exactly)
{
    for (int l : MARGINS)
        for (int t : MARGINS)
            for (int r : MARGINS)
                for (int b : MARGINS)
                {
                    const NinePatchData patch = patchWith(l, t, r, b);
                    for (int width = l + r; width <= 136; width += 8)
                        for (int height = t + b; height <= 104; height += 8)
                        {
                            std::vector<int> covered(size_t(width * height), 0);
                            bool legal = true;
                            nine_patch::forEachPiece(patch, width, height, [&](int piece, int x, int y) {
                                const int w = patch.pieces[piece].width, h = patch.pieces[piece].height;
                                legal = legal && w > 0 && x >= 0 && y >= 0 && x + w <= width && y + h <= height;
                                if (legal)
                                    for (int yy = y; yy < y + h; yy++)
                                        for (int xx = x; xx < x + w; xx++)
                                            covered[size_t(yy * width + xx)]++;
                            });
                            bool once = legal;
                            for (int c : covered)
                                once = once && c == 1;
                            CHECK(once);
                        }
                }
}

TEST(nine_patch_box_of_240_by_64_takes_24_sprites)
{
    const NinePatchData patch = patchWith(16, 16, 16, 16);
    int count = 0;
    nine_patch::forEachPiece(patch, 240, 64, [&](int, int, int) { count++; });
    // 4 corners, 7 pieces for each of the top and bottom edges (6 x 32 + 16), one 16x32 for each
    // side, and the centre row 208x32 as 3 x 64 + 16.
    CHECK(count == 24);
    CHECK(nine_patch::drawnSide(245, 16, 16) == 240 && nine_patch::drawnSide(20, 16, 16) == 32);
}
