// A spark (scenes/title.scene.json): drifts across the screen and wraps around. On the title,
// the echo turns each into a streak of light.

#pragma once

#include "look.h"

#include "duality/nodes/2d/canvas/sprite2d.h"

/// A sprite that drifts at a steady velocity and wraps around the screen's edges.
class Spark : public Sprite2D
{
    DL_NODE(Spark, Sprite2D)

public:
    /// Pixels per frame.
    Vector2 velocity{2, 0};

    void process() override
    {
        position += velocity;
        if (position.x > 264)
            position.x -= 272;
        if (position.x < -8)
            position.x += 272;
        if (position.y > 200)
            position.y -= 208;
        if (position.y < -8)
            position.y += 208;
        rotation = (rotation + 600) & 0x7FFF;
    }
};
