// The art-swap check (scenes/swap.scene.json) for G11 in docs/engine-gaps-plan.md: art changed
// while the hardware still draws the last frame must not show until the frame is committed.
//
// Once a second the art changes, then process() stalls 200 ms, as a card read or a scene's
// ready() might. Without G11's queue and pending frees, the stalled frame shows the new tiles under
// the old palettes and sprite table for those 200 ms:
//   - left, six image textures rewritten in place: each picture's palette makes the other
//     picture's colours magenta, so new tiles under the old palette flash magenta;
//   - right, six sprites swap between a 32x32 and a 64x64 texture: the new one, allocated where the
//     old one was freed, shows torn through the old sprite's size.
// With G11 neither shows: the swap is clean, one frame after the stall.

#pragma once

#include "duality/core/color.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/platform/platform.h"
#include "duality/render/textures/image_texture.h"
#include "duality/render/textures/texture.h"

#include <cstdint>
#include <cstdio>

namespace art_swap {

constexpr int SIDE = 64, PICTURE_BYTES = SIDE * SIDE / 2;
constexpr uint16_t MAGENTA = rgb15(31, 0, 31);

// A pixel of a 64x64 4bpp picture in the hardware's tile order (8x8 tiles, left to right, top to
// bottom; two pixels a byte, the left one in the low 4 bits).
inline void setPixel(uint8_t *tiles, int x, int y, int colour)
{
    uint8_t &byte = tiles[((y / 8) * (SIDE / 8) + x / 8) * 32 + (y % 8) * 4 + (x % 8) / 2];
    byte = x % 2 ? uint8_t((byte & 0x0F) | colour << 4) : uint8_t((byte & 0xF0) | colour);
}

// Picture A: green rings in colours 1-2. Picture B: orange diagonal stripes in colours 3-4. Each
// palette makes the other's colours magenta.
struct Pictures
{
    uint8_t ringTiles[PICTURE_BYTES] = {}, stripeTiles[PICTURE_BYTES] = {};
    uint16_t ringPalette[16] = {}, stripePalette[16] = {};

    Pictures()
    {
        for (int y = 0; y < SIDE; y++)
            for (int x = 0; x < SIDE; x++)
            {
                const int dx = 2 * x - 63, dy = 2 * y - 63, r2 = dx * dx + dy * dy;
                if (r2 < 62 * 62)
                    setPixel(ringTiles, x, y, (r2 / 400) % 2 ? 1 : 2);
                setPixel(stripeTiles, x, y, ((x + y) / 8) % 2 ? 3 : 4);
            }
        ringPalette[1] = rgb15(6, 24, 8);
        ringPalette[2] = rgb15(16, 31, 14);
        ringPalette[3] = ringPalette[4] = MAGENTA;
        stripePalette[1] = stripePalette[2] = MAGENTA;
        stripePalette[3] = rgb15(31, 16, 2);
        stripePalette[4] = rgb15(31, 26, 12);
    }
};
inline Pictures pictures;

inline ImageTextureOf<SIDE, SIDE> images[6] = {
    ImageTextureOf<SIDE, SIDE>("swap0"), ImageTextureOf<SIDE, SIDE>("swap1"), ImageTextureOf<SIDE, SIDE>("swap2"),
    ImageTextureOf<SIDE, SIDE>("swap3"), ImageTextureOf<SIDE, SIDE>("swap4"), ImageTextureOf<SIDE, SIDE>("swap5"),
};

// The swapped pair, in the shared palette (render::setPalette below): a small blue square with a
// frame, and a large yellow cross on a dark square.
inline void drawSmall(Canvas &c)
{
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
            c.set(x, y, x < 3 || y < 3 || x > 28 || y > 28 ? 2 : 1);
}
inline void drawLarge(Canvas &c)
{
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++)
            c.set(x, y, (x > 26 && x < 37) || (y > 26 && y < 37) ? 4 : 3);
}
inline Texture smallTexture = Texture::procedural("swap_small", 32, 32, drawSmall);
inline Texture largeTexture = Texture::procedural("swap_large", 64, 64, drawLarge);
inline constexpr uint16_t SHARED_PALETTE[] = {rgb15(6, 10, 28), rgb15(24, 28, 31), rgb15(6, 6, 8),
                                              rgb15(31, 28, 4)};

} // namespace art_swap

/// Changes art once a second and then stalls 200 ms (G11's check: no flash when art changes).
class ArtSwap : public Node2D
{
    DL_NODE(ArtSwap, Node2D)

public:
    void ready() override
    {
        using namespace art_swap;
        render::setPalette(1, SHARED_PALETTE, 4);
        render::setBackdrop(rgb15(4, 6, 12));
        char name[4];
        for (int i = 0; i < 6; i++)
        {
            images[i].set(pictures.ringTiles, pictures.ringPalette);
            std::snprintf(name, sizeof name, "R%d", i);
            getNode<Sprite2D>(name)->setTexture(&images[i].texture());
            std::snprintf(name, sizeof name, "S%d", i);
            getNode<Sprite2D>(name)->setTexture(&smallTexture);
        }
    }

    void process() override
    {
        using namespace art_swap;
        if (++frames_ % 60 != 0)
            return;
        rings_ = !rings_;
        char name[4];
        for (int i = 0; i < 6; i++)
        {
            images[i].set(rings_ ? pictures.ringTiles : pictures.stripeTiles,
                          rings_ ? pictures.ringPalette : pictures.stripePalette);
            std::snprintf(name, sizeof name, "S%d", i);
            getNode<Sprite2D>(name)->setTexture(rings_ ? &smallTexture : &largeTexture);
        }
        const uint32_t start = platform::ticks();
        while (platform::ticksToMicros(platform::ticks() - start) < 200000)
        {
        }
    }

private:
    uint32_t frames_ = 0;
    bool rings_ = true;
};
