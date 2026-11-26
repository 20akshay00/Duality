// Platformer: duality's tile map test game (phase 13; docs/tilemaps.html). Its
// level is maps/level1.tmj, made in Tiled: two tile layers (with collision shapes
// per tile: boxes, slopes, one-way planks), and an object layer that places the
// walker (scenes/walker.scene.json) and coins (scenes/coin.scene.json). The walker
// is a CharacterBody2D: run with left / right, jump with A, B or up (hold for
// higher). The HUD shows the coins and the kind of tile underfoot.

#include "duality/core/color.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/label.h"
#include "duality/nodes/2d/area2d.h"
#include "duality/nodes/2d/physics_body2d.h"
#include "duality/nodes/2d/character_body2d.h"
#include "duality/nodes/2d/sprite2d.h"
#include "duality/nodes/2d/tile_map_layer.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/renderer.h"
#include "duality/render/texture.h"

#include <algorithm>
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

int coinsCollected = 0; // over the whole run (a global: it outlives scenes)

// The player: a CharacterBody2D. Units are pixels and frames (1/60 s).
class Walker : public CharacterBody2D
{
    DL_NODE(Walker, CharacterBody2D)

public:
    fx12 runSpeed = 2;
    fx12 gravity = fx12::fromRaw(1024); // 0.25 px per frame, each frame
    fx12 jumpSpeed = 5;                 // up to 50 px high (v^2 / 2g)
    fx12 maxFallSpeed = 6;

    void process() override
    {
        velocity.x = (input::held("right") ? runSpeed : fx12(0)) - (input::held("left") ? runSpeed : fx12(0));
        // On the floor, only this frame's gravity (pressing onto it): speed gained
        // running up a slope doesn't carry the walker off its top.
        velocity.y = isOnFloor() ? gravity : std::min(velocity.y + gravity, maxFallSpeed);
        if (isOnFloor() && input::pressed("jump"))
            velocity.y = -jumpSpeed;
        if (velocity.y < 0 && !input::held("jump"))
            velocity.y = std::max(velocity.y, -jumpSpeed / 3); // let go early: a lower jump
        moveAndSlide();
    }
};

DL_TYPE(Walker, DL_FIELD(runSpeed), DL_FIELD(gravity), DL_FIELD(jumpSpeed), DL_FIELD(maxFallSpeed));

// A coin: an area that bobs (its sprite does) and is collected by the walker. Its
// value is set per coin in Tiled (a custom property).
class Coin : public Area2D
{
    DL_NODE(Coin, Area2D)

public:
    int value = 1;
    NodeRef<Sprite2D> sprite; // "sprite"

    void process() override
    {
        // A 32-frame triangle wave, 2 pixels each way; coins further right lag behind.
        const int t = (phase_++ + position.x.roundToInt() / 8) & 31;
        sprite->position.y = fx12((t < 16 ? t : 32 - t) / 4 - 2);
    }

    void collect(PhysicsBody2D &body)
    {
        if (!body.is<Walker>() || isQueuedForFree())
            return;
        coinsCollected += value;
        queueFree();
    }

private:
    int phase_ = 0;
};

DL_TYPE(Coin, DL_FIELD(value), DL_FIELD(sprite), DL_METHOD(collect));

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
        if (std::strcmp(kind, shownKind_) != 0 || coinsCollected != shownCoins_)
        {
            std::snprintf(shownKind_, sizeof shownKind_, "%s", kind);
            shownCoins_ = coinsCollected;
            char text[48];
            std::snprintf(text, sizeof text, "coins: %d   on: %s", coinsCollected, kind);
            hint->setText(text);
        }
    }

private:
    char shownKind_[16] = "";
    int shownCoins_ = -1;
};

DL_TYPE(World, DL_FIELD(ground), DL_FIELD(walker), DL_FIELD(hint));
