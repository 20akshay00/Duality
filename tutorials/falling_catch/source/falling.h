#pragma once

#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/tween.h"

/// Something on the cat's shelf: crockery (scenes/crockery) or a cactus (scenes/cactus). It stands
/// there until the cat tips it, then falls and frees itself once it is past the bottom screen.
class Falling : public Area2D
{
    DL_NODE(Falling, Area2D)

public:
    /// How fast it falls, in pixels per frame.
    fx12 speed = 1;
    /// True for a cactus: catching it costs a life instead of scoring.
    bool bad = false;
    /// The picture; crockery shows one of the texture's three frames.
    NodeRef<Sprite2D> sprite;

    void ready() override
    {
        // Pops up on the shelf.
        sprite->scale = {0.5_fx, 0.5_fx};
        createTween().tweenProperty(*sprite, "scale", Vector2{1, 1}, 12).setTrans(Trans::Back).setEase(Ease::Out);
    }

    /// Starts the fall; it turns the way it was pushed (1: right, -1: left).
    void tip(int side)
    {
        falling_ = true;
        turn_ = side * 200;
    }

    void process() override
    {
        if (!falling_)
            return;
        position.y += speed;
        sprite->rotation += turn_;
        if (position.y > 448 + 16) // below the bottom screen (world y 256 to 448)
            queueFree();
    }

private:
    bool falling_ = false;
    int turn_ = 0; // how far it turns each frame; 32768 is a full turn
};
