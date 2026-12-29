#pragma once

#include "duality/audio/audio.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/tween.h"

/// Something from the shelf: crockery (scenes/crockery) or a cactus (scenes/cactus). It stands on the
/// shelf until the cat tips it over, then falls, and breaks if it reaches the floor.
class Falling : public Area2D
{
    DL_NODE(Falling, Area2D)

public:
    /// How fast it falls, in pixels per frame.
    fx12 speed = 1;
    /// True for a cactus: catching it costs a life instead of scoring.
    bool bad = false;
    /// The picture.
    NodeRef<Sprite2D> sprite;
    /// How many of the picture's frames show it whole. The same number follow with it in pieces.
    int wholeFrames = 1;

    void ready() override
    {
        // Pops up on the shelf.
        sprite->scale = {0.5_fx, 0.5_fx};
        createTween().tweenProperty(*sprite, "scale", Vector2{1, 1}, 12).setTrans(Trans::Back).setEase(Ease::Out);
    }

    /// Starts the fall, turning the way it was pushed: 1 for right, -1 for left.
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
        if (position.y >= 420) // the rug
            smash();
    }

private:
    void smash()
    {
        falling_ = false;
        sprite->rotation = 0;
        sprite->frame += wholeFrames;
        audio::play("smash");
        createTween().tweenInterval(40).tweenCallback<&Falling::queueFree>(this);
    }

    bool falling_ = false;
    int turn_ = 0; // how far it turns each frame; 32768 is a full turn
};
