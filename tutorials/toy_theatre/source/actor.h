#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/object/node_ref.h"

/// The actor, who runs and jumps across the stage.
class Actor : public CharacterBody2D
{
    DL_NODE(Actor, CharacterBody2D)

public:
    /// Running speed, in pixels per frame.
    fx12 speed = 1.5;
    /// How much faster it falls each frame.
    fx12 gravity = 0.25;
    /// The upward speed a jump starts with, in pixels per frame.
    fx12 jumpSpeed = 5;
    /// Its picture.
    NodeRef<Sprite2D> sprite;

    void ready() override { start_ = position; }

    void process() override
    {
        velocity.x = input::axis("left", "right") * speed;
        velocity.y = isOnFloor() ? gravity : velocity.y + gravity;
        if (isOnFloor() && input::pressed("jump"))
            velocity.y = -jumpSpeed;
        moveAndSlide();

        // Its picture: 0 stands, 1 to 3 run, 4 is in the air.
        if (velocity.x != 0)
            sprite->scale.x = velocity.x < 0 ? -1 : 1; // drawn facing right, mirrored to face left
        steps_ = velocity.x != 0 ? steps_ + 1 : 0;
        constexpr int RUN[] = {1, 2, 3, 2};
        sprite->frame = !isOnFloor() ? 4 : velocity.x != 0 ? RUN[steps_ / 6 % 4] : 0;

        if (position.y > 220) // fell through the gap in the stage
        {
            position = start_;
            velocity = {0, 0};
        }
    }

private:
    Vector2 start_;
    int steps_ = 0;
};
