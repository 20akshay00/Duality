#pragma once

#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/object/node_ref.h"

/// Something falling from the ledge: treasure (scenes/treasure) or a fireball
/// (scenes/fireball). It falls straight down and frees itself once it is past the bottom screen.
class Falling : public Area2D
{
    DL_NODE(Falling, Area2D)

public:
    /// How fast it falls, in pixels per frame.
    fx12 speed = 1;
    /// True for a fireball: catching it costs a life instead of scoring.
    bool bad = false;
    /// The picture; treasure shows one of the texture's three frames.
    NodeRef<Sprite2D> sprite;

    void process() override
    {
        position.y += speed;
        if (position.y > 448 + 16) // below the bottom screen (world y 256 to 448)
            queueFree();
    }
};
