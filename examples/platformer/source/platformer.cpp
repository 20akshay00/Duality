// Platformer: duality's tile map test game (phase 13; docs/tilemaps.html). Its
// level is maps/level1.tmj, made in Tiled. For now (13c) a walker the D-pad moves
// freely, with a camera; physics with the tiles comes in 13d.

#include "duality/core/color.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/node2d.h"
#include "duality/nodes/tree/renderer.h"
#include "duality/render/texture.h"

#include <iterator>

enum Colour : uint8_t { CLEAR, BODY, EYE, FEET };
const uint16_t PALETTE[] = {rgb15(31, 22, 6), rgb15(4, 4, 8), rgb15(20, 8, 4)};

void drawPlayer(Canvas &c) // a 12x14 round character in 16x16
{
    for (int y = 2; y < 16; y++)
        for (int x = 2; x < 14; x++)
        {
            const int dx = 2 * x - 15, dy = 2 * y - 17;
            if (dx * dx + dy * dy <= 12 * 12 + 4)
                c.set(x, y, y >= 14 ? FEET : BODY);
        }
    c.set(9, 6, EYE);
    c.set(9, 7, EYE);
    c.set(12, 6, EYE);
    c.set(12, 7, EYE);
}

Texture playerTexture = Texture::procedural("player", 16, 16, drawPlayer);

class World : public Node2D
{
    DL_NODE(World, Node2D)

public:
    void ready() override
    {
        render::setPalette(1, PALETTE, int(std::size(PALETTE)));
        render::setBackdrop(rgb15(17, 24, 31)); // sky
    }
};

DL_TYPE(World);

class Walker : public Node2D
{
    DL_NODE(Walker, Node2D)

public:
    fx12 speed = 3;

    void process() override
    {
        if (input::held(input::Button::Left))
            position.x -= speed;
        if (input::held(input::Button::Right))
            position.x += speed;
        if (input::held(input::Button::Up))
            position.y -= speed;
        if (input::held(input::Button::Down))
            position.y += speed;
    }
};

DL_TYPE(Walker, DL_FIELD(speed));
