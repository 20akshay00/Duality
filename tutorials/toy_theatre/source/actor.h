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
        if (velocity.x != 0)
            sprite->scale.x = velocity.x < 0 ? -1 : 1;
        if (position.y > 220) // fell through the gap in the stage
        {
            position = start_;
            velocity = {0, 0};
        }
    }

private:
    Vector2 start_;
};
