// The level (scenes/level.scene.json): a one-screen scene with a ball bouncing in a
// world of its own. Its clock shows that it keeps running while the other screen's
// scene changes, and that a swap or a move doesn't reload it.

#pragma once

#include "look.h"

#include "duality/nodes/2d/canvas/label.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/object/node_ref.h"

#include <cstdint>

/// A ball bouncing off the edges of its screen, and a clock: frames since the level loaded.
class Level : public Node2D
{
    DL_NODE(Level, Node2D)

public:
    /// The ball.
    NodeRef<Sprite2D> ball;
    /// The clock's label.
    NodeRef<Label> clock;

    void ready() override { setLook(); }

    void process() override
    {
        // The screen is 256 x 192 in a Single scene's world, whichever screen it is on.
        const Vector2 next = ball->position + velocity_;
        if (next.x < fx12(4) || next.x > fx12(252))
            velocity_.x = -velocity_.x;
        if (next.y < fx12(4) || next.y > fx12(188))
            velocity_.y = -velocity_.y;
        ball->position = ball->position + velocity_;
        if (++frames_ % 30 == 0) // twice a second: a label is redrawn when its text changes
            clock->format("running for %u s, never reloaded", unsigned(frames_ / 60));
    }

private:
    Vector2 velocity_{2, 1};
    uint32_t frames_ = 0;
};
