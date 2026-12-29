// What both of the example's scenes share: the sprite palette, the backdrop and two
// procedural textures (a ball, and a dot that marks the focused button).

#pragma once

#include "duality/core/color.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/render/textures/texture.h"

#include <cstdint>
#include <iterator>

enum Colour : uint8_t { CLEAR, BALL, DOT };

inline constexpr uint16_t PALETTE[] = {rgb15(31, 20, 8), rgb15(31, 31, 31)};

inline void drawBall(Canvas &c) // a disc 8 pixels across
{
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
        {
            const int dx = 2 * x - 7, dy = 2 * y - 7;
            if (dx * dx + dy * dy <= 64)
                c.set(x, y, BALL);
        }
}

inline void drawDot(Canvas &c) // a 4x4 square in the middle
{
    for (int y = 2; y < 6; y++)
        for (int x = 2; x < 6; x++)
            c.set(x, y, DOT);
}

inline Texture ballTexture = Texture::procedural("ball", 8, 8, drawBall);
inline Texture dotTexture = Texture::procedural("dot", 8, 8, drawDot);

inline void setLook()
{
    render::setPalette(1, PALETTE, int(std::size(PALETTE)));
    render::setBackdrop(rgb15(4, 6, 12));
}
