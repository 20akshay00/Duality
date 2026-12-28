#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/object/signal.h"

/// The gardener, who walks through the present on the top screen.
class Gardener : public CharacterBody2D
{
    DL_NODE(Gardener, CharacterBody2D)

public:
    /// Walking speed, in pixels per frame.
    fx12 speed = 1.5;
    /// How much faster it falls each frame.
    fx12 gravity = 0.25;
    /// The upward speed a jump starts with, in pixels per frame.
    fx12 jumpSpeed = 5;
    /// Its picture.
    NodeRef<Sprite2D> sprite;
    /// Emitted when it falls into a pit.
    Signal<> fell;

    void process() override
    {
        velocity.x = input::axis("left", "right") * speed;
        velocity.y = isOnFloor() ? gravity : velocity.y + gravity;
        if (isOnFloor() && input::pressed("jump"))
            velocity.y = -jumpSpeed;
        moveAndSlide();
        if (velocity.x != 0)
            sprite->scale.x = velocity.x < 0 ? -1 : 1;
        if (isOnFloor() && position.y > 140) // on the floor, not on a tree
            safe_ = position;
        if (position.y > 230) // fell into a pit
        {
            position = safe_;
            velocity = {0, 0};
            fell.emit();
        }
    }

private:
    Vector2 safe_; // where it last stood on the floor
};
