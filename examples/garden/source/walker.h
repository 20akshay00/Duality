#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/object/node_ref.h"

/// Someone who walks in four directions, seen from above.
class Walker : public CharacterBody2D
{
    DL_NODE(Walker, CharacterBody2D)

public:
    /// Walking speed, in pixels per frame.
    fx12 speed = 1.25;
    /// Its picture: a row of three frames for each way it can face.
    NodeRef<Sprite2D> sprite;

    void process() override
    {
        velocity = input::vector("left", "right", "up", "down") * speed;
        moveAndSlide();

        if (velocity.x != 0)
        {
            facing_ = Side;
            sprite->scale.x = velocity.x < 0 ? -1 : 1; // drawn facing right, mirrored to face left
        }
        else if (velocity.y != 0)
            facing_ = velocity.y < 0 ? Up : Down;

        const bool walking = velocity.x != 0 || velocity.y != 0;
        steps_ = walking ? steps_ + 1 : 0;
        constexpr int WALK[] = {1, 0, 2, 0}; // one foot, standing, the other foot, standing
        sprite->frame = facing_ * 3 + (walking ? WALK[steps_ / 8 % 4] : 0);
    }

private:
    enum Facing { Down, Up, Side }; // the rows of art/knight.png
    Facing facing_ = Down;
    int steps_ = 0;
};
