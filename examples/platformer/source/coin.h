// A coin (scenes/coin.scene.json): placed by the map, collected by the walker.

#pragma once

#include "colours.h"
#include "walker.h"

#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/particles/particles2d.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/render/textures/texture.h"

inline void drawCoin(Canvas &c) // a 10x12 coin in 16x16, with a rim and a shine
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

inline Texture coinTexture = Texture::procedural("coin", 16, 16, drawCoin);

inline int coinsCollected = 0; // over the whole run (a global: it outlives scenes)

/// A coin that bobs and is collected when the walker touches it. Placed by the map (objects of class
/// "coin"), each with its value.
class Coin : public Area2D
{
    DL_NODE(Coin, Area2D)

public:
    /// How many coins it counts for (set per coin in Tiled).
    int value = 1;
    /// The sprite that bobs.
    NodeRef<Sprite2D> sprite; // "Sprite"
    /// The sparks it bursts into when collected (a one-shot Particles2D, not emitting until then).
    NodeRef<Particles2D> burst; // "Burst"

    void process() override
    {
        // A 32-frame triangle wave, 2 pixels each way; coins further right lag behind.
        const int t = (phase_++ + position.x.roundToInt() / 8) & 31;
        sprite->position.y = fx12((t < 16 ? t : 32 - t) / 4 - 2);
    }

    /// Connected to bodyEntered: the walker collects the coin.
    void collect(PhysicsBody2D &body)
    {
        if (!body.is<Walker>() || collected_)
            return;
        collected_ = true;
        coinsCollected += value;
        sprite->visible = false;
        burst->emitting = true; // the coin goes when the sparks have: burstFinished
    }

    /// Connected to the burst's finished: the last spark has died.
    void burstFinished(Particles2D &) { queueFree(); }

private:
    int phase_ = 0;
    bool collected_ = false;
};
