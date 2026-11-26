// Platformer: duality's tile map test game (phase 13; docs/tilemaps.html). Its
// level is maps/level1.tmj, made in Tiled: two tile layers, and an object layer
// that places the walker (scenes/walker.scene.json) and coins (scenes/coin.scene.json).
// For now (13c) the D-pad moves the walker freely, with a camera; the HUD shows
// the kind of tile under it (a tile property set in Tiled); the water animates.
// Physics with the tiles comes in 13d.

#include "duality/core/color.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/label.h"
#include "duality/nodes/2d/sprite2d.h"
#include "duality/nodes/2d/tile_map_layer.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/renderer.h"
#include "duality/render/texture.h"

#include <cstdio>
#include <cstring>
#include <iterator>

enum Colour : uint8_t { CLEAR, BODY, EYE, FEET, GOLD, GOLD_DARK, SHINE };
const uint16_t PALETTE[] = {rgb15(31, 22, 6), rgb15(4, 4, 8), rgb15(20, 8, 4), rgb15(31, 26, 4), rgb15(22, 16, 2),
                            rgb15(31, 31, 24)};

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

void drawCoin(Canvas &c) // a 10x12 coin in 16x16, with a rim and a shine
{
    for (int y = 2; y < 14; y++)
        for (int x = 3; x < 13; x++)
        {
            const int dx = 2 * x - 15, dy = 2 * y - 15;
            const int d = dx * dx * 36 / 25 + dy * dy; // an ellipse 10 wide, 12 high
            if (d <= 12 * 12)
                c.set(x, y, d > 9 * 9 ? GOLD_DARK : GOLD);
        }
    c.set(6, 5, SHINE);
    c.set(6, 6, SHINE);
    c.set(7, 4, SHINE);
}

Texture playerTexture = Texture::procedural("player", 16, 16, drawPlayer);
Texture coinTexture = Texture::procedural("coin", 16, 16, drawCoin);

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

// A coin: bobs up and down. Its value is set per coin in Tiled (a custom property).
class Coin : public Sprite2D
{
    DL_NODE(Coin, Sprite2D)

public:
    int value = 1;

    void ready() override { baseY_ = position.y; }
    void process() override
    {
        // A 32-frame triangle wave, 2 pixels each way; coins further right lag behind.
        const int t = (phase_++ + position.x.roundToInt() / 8) & 31;
        position.y = baseY_ + (t < 16 ? t : 32 - t) / 4 - 2;
    }

private:
    fx12 baseY_;
    int phase_ = 0;
};

DL_TYPE(Coin, DL_FIELD(value));

// The world: the level (an instance of the map's scene) and the HUD.
class World : public Node2D
{
    DL_NODE(World, Node2D)

public:
    NodeRef<TileMapLayer> ground; // "level/ground"
    NodeRef<Walker> walker;       // "level/objects/walker"
    NodeRef<Label> hint;

    void ready() override
    {
        render::setPalette(1, PALETTE, int(std::size(PALETTE)));
        render::setBackdrop(rgb15(17, 24, 31)); // sky
    }

    void process() override
    {
        // The tile under the walker's feet, and what Tiled says it is.
        const TileData tile = ground->cellTileData(ground->worldToMap(walker->globalPosition() + Vector2{0, 9}));
        const char *kind = tile.valid() ? tile.customString("kind") : "air";
        if (std::strcmp(kind, shown_) != 0)
        {
            std::snprintf(shown_, sizeof shown_, "%s", kind);
            char text[48];
            std::snprintf(text, sizeof text, "D-pad: move   on: %s", kind);
            hint->setText(text);
        }
    }

private:
    char shown_[16] = "";
};

DL_TYPE(World, DL_FIELD(ground), DL_FIELD(walker), DL_FIELD(hint));
