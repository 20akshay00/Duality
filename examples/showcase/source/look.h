// What Hinge's scenes share: the sprite palette, the sprites drawn in code, and the way
// back to the hub. Backgrounds are art files (art/, written by make_art.py).

#pragma once

#include "duality/app.h"
#include "duality/core/color.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_stage.h"
#include "duality/render/textures/texture.h"

#include <cstdint>
#include <iterator>

enum Colour : uint8_t
{
    CLEAR,
    WHITE,
    GOLD,
    ORANGE,
    CYAN,
    PINK,
    INK,
    RED,
    GREY,
    BLUE,
    SKIN,
    BROWN,
    GLASS,
};

inline constexpr uint16_t PALETTE[] = {
    rgb15(31, 31, 31), rgb15(31, 26, 8), rgb15(31, 16, 4), rgb15(10, 28, 31), rgb15(31, 8, 22), rgb15(3, 3, 6),
    rgb15(28, 4, 4),   rgb15(18, 18, 20), rgb15(6, 12, 28), rgb15(30, 22, 16), rgb15(16, 9, 4), rgb15(14, 24, 30),
};

// The palette and backdrop for a scene (each scene's root calls it in ready()).
inline void setLook(uint16_t backdrop)
{
    render::setPalette(1, PALETTE, int(std::size(PALETTE)));
    render::setBackdrop(backdrop);
}

inline bool inDisc(int x, int y, int cx2, int cy2, int r2) // pixel (x, y) in the disc, all in half pixels
{
    const int dx = 2 * x + 1 - cx2, dy = 2 * y + 1 - cy2;
    return dx * dx + dy * dy <= r2 * r2;
}

inline void drawSpark(Canvas &c) // a four-pointed star, 8x8
{
    for (int i = 0; i < 8; i++)
    {
        c.set(i, 3, i == 3 || i == 4 ? WHITE : GOLD);
        c.set(3, i, i == 3 || i == 4 ? WHITE : GOLD);
    }
    c.set(4, 4, WHITE);
}

inline void drawGlow(Canvas &c) // a firefly's body, 8x8
{
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
            if (inDisc(x, y, 8, 8, 6))
                c.set(x, y, inDisc(x, y, 8, 8, 3) ? WHITE : CYAN);
}

inline void drawLightShape(Canvas &c) // a firefly's light: a disc, 32x32 (its pixels are a window)
{
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
            if (inDisc(x, y, 32, 32, 30))
                c.set(x, y, WHITE);
}

inline void drawWanderer(Canvas &c) // a hooded figure holding a lantern, 16x16, facing right
{
    for (int y = 2; y < 15; y++)
        for (int x = 3; x < 11; x++)
        {
            const bool body = (y >= 6 && x >= 3 && x <= 10) || inDisc(x, y, 14, 10, 7);
            if (body)
                c.set(x, y, y < 6 ? BLUE : (x == 3 || x == 10 ? INK : BLUE));
        }
    c.set(8, 5, SKIN);
    c.set(9, 5, SKIN);
    for (int y = 8; y < 13; y++) // the lantern, held out
        for (int x = 11; x < 15; x++)
            c.set(x, y, (x == 11 || x == 14 || y == 8 || y == 12) ? BROWN : GOLD);
    c.set(12, 7, BROWN);
}

inline void drawBoat(Canvas &c) // a small sailing boat, 32x32
{
    for (int y = 4; y < 22; y++) // the sail
        for (int x = 15; x < 15 + (y - 3) * 10 / 18; x++)
            c.set(x, y, WHITE);
    for (int y = 2; y < 24; y++)
        c.set(14, y, BROWN); // the mast
    for (int y = 23; y < 28; y++) // the hull
        for (int x = 4 + (y - 23); x < 28 - (y - 23); x++)
            c.set(x, y, y == 23 ? GOLD : ORANGE);
}

inline void drawCar(Canvas &c) // a car from behind, 32x32
{
    for (int y = 12; y < 28; y++)
        for (int x = 4; x < 28; x++)
        {
            const bool cabin = y < 18 && (x < 9 || x > 22);
            if (cabin)
                continue;
            c.set(x, y, y < 18 ? GLASS : y == 18 ? WHITE : RED);
        }
    for (int x = 6; x < 26; x++)
        c.set(x, 11, RED);
    for (int y = 24; y < 30; y++) // the wheels
    {
        for (int x = 2; x < 7; x++)
            c.set(x, y, INK);
        for (int x = 25; x < 30; x++)
            c.set(x, y, INK);
    }
    for (int x = 6; x < 10; x++) // the lights
        c.set(x, 21, ORANGE);
    for (int x = 22; x < 26; x++)
        c.set(x, 21, ORANGE);
}

inline void drawMarker(Canvas &c) // the radar's car: an arrow pointing up, 8x8
{
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
        {
            const int half = y / 2;
            if (x >= 3 - half && x <= 4 + half && y < 7)
                c.set(x, y, y < 2 ? WHITE : PINK);
        }
}

inline void drawDot(Canvas &c) // a 4x4 square, the menu's focus marks
{
    for (int y = 2; y < 6; y++)
        for (int x = 2; x < 6; x++)
            c.set(x, y, CYAN);
}

inline Texture sparkTexture = Texture::procedural("spark", 8, 8, drawSpark);
inline Texture glowTexture = Texture::procedural("glow", 8, 8, drawGlow);
inline Texture lightTexture = Texture::procedural("light", 32, 32, drawLightShape);
inline Texture wandererTexture = Texture::procedural("wanderer", 16, 16, drawWanderer);
inline Texture boatTexture = Texture::procedural("boat", 32, 32, drawBoat);
inline Texture carTexture = Texture::procedural("car", 32, 32, drawCar);
inline Texture markerTexture = Texture::procedural("marker", 8, 8, drawMarker);
inline Texture dotTexture = Texture::procedural("dot", 8, 8, drawDot);

// Back to the hub: the title on top, the menu below.
inline void backToHub() { app::stage().changeScenes("title", "menu", Transition::fade(16).keepMusic()); }
