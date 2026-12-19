// The particles' pictures: two 8x8 strips of 6 frames, each frame a little smaller than the one before.
// A Particles2D plays its texture's frames once over each particle's life, so the strips are how a
// puff of dust thins out and a spark dies down. Procedural textures have one frame, so these are built
// as imported art would be: 4bpp tiles (two pixels a byte, low nibble first) and a palette of their own,
// computed when compiling.

#pragma once

#include "duality/core/color.h"
#include "duality/render/textures/texture.h"

#include <array>
#include <cstdint>

namespace particle_art {

constexpr int FRAMES = 6;

// Colour index (0: clear) of pixel (x, y) of a dust frame: a disc, shrinking, grainier as it fades.
constexpr int dust(int frame, int x, int y)
{
    const int dx = 2 * x - 7, dy = 2 * y - 7; // half pixels from the centre
    const int r = 7 - frame;                    // 3.5 pixels down to 1
    const int d = dx * dx + dy * dy;
    if (d > r * r || (frame >= 3 && ((x + y) & 1)))
        return 0;
    return d > (r - 2) * (r - 2) ? 2 : 1;
}

// A spark frame: a four-pointed star whose arms shorten.
constexpr int spark(int frame, int x, int y)
{
    const int dx = 2 * x - 7, dy = 2 * y - 7;
    const int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    const int arm = 7 - frame;
    if (!((ax <= 1 && ay <= arm) || (ay <= 1 && ax <= arm)))
        return 0;
    if (ax <= 1 && ay <= 1)
        return 1;                       // the bright centre
    return ax + ay >= arm ? 3 : 2;      // the arms, darker at the tips
}

template <int (*PIXEL)(int, int, int)>
constexpr std::array<uint8_t, FRAMES * 32> strip()
{
    std::array<uint8_t, FRAMES * 32> tiles{};
    for (int f = 0; f < FRAMES; f++)
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x += 2)
                tiles[f * 32 + y * 4 + x / 2] = uint8_t(PIXEL(f, x, y) | PIXEL(f, x + 1, y) << 4);
    return tiles;
}

inline constexpr uint16_t TICKS[FRAMES] = {1, 1, 1, 1, 1, 1};

inline constexpr uint16_t DUST_PALETTE[] = {rgb15(31, 31, 30), rgb15(22, 20, 18)};
inline constexpr auto DUST_TILES = strip<dust>();
inline constexpr TextureData DUST{SpriteFormat::Bpp4, 8, 8, 2, FRAMES, DUST_PALETTE, DUST_TILES.data(), TICKS, 0,
                                  nullptr};

inline constexpr uint16_t SPARK_PALETTE[] = {rgb15(31, 31, 24), rgb15(31, 26, 4), rgb15(22, 16, 2)};
inline constexpr auto SPARK_TILES = strip<spark>();
inline constexpr TextureData SPARK{SpriteFormat::Bpp4, 8, 8, 3, FRAMES, SPARK_PALETTE, SPARK_TILES.data(), TICKS, 0,
                                   nullptr};

} // namespace particle_art

inline Texture dustTexture = Texture::fromData("dust", particle_art::DUST);
inline Texture sparkTexture = Texture::fromData("spark", particle_art::SPARK);
