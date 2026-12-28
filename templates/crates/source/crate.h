// A crate (scenes/crate.scene.json), copied into the game by the editor (Templates > Crates) and then the
// game's own to change. Instance it in a level seen from the side. A CharacterBody2D whose `pushStrength` is
// above 0 pushes it by walking into it; the crate's `weight` says how hard that is. Crates stack, push the next
// one in a row, and ride moving platforms.

#pragma once

#include "duality/nodes/2d/physics/character_body2d.h"

#include <algorithm>

/// Falls, slides on a little after a push, and is pushed by characters.
class Crate : public CharacterBody2D
{
    DL_NODE(Crate, CharacterBody2D)

public:
    /// How much the fall speed grows each frame, in pixels per frame.
    /// @range 0 2 0.05
    fx12 gravity = 0.25;
    /// The fastest it falls, in pixels per frame.
    /// @range 0 16 0.5
    fx12 maxFallSpeed = 6;
    /// How much speed it loses each frame on the ground after a push, in pixels per frame. Low is ice.
    /// @range 0 2 0.01
    fx12 friction = 0.25;

    void process() override
    {
        const fx12 pushed = pushedMotion().x;
        if (pushed != 0)
            slide_ = pushed; // the pusher has moved it already; it slides on by itself once the push ends
        else if (isOnFloor())
            slide_ = slide_ > 0 ? std::max(slide_ - friction, fx12(0)) : std::min(slide_ + friction, fx12(0));
        velocity.x = pushed != 0 ? fx12(0) : slide_;
        velocity.y = std::min(velocity.y + gravity, maxFallSpeed);
        moveAndSlide();
        if (isOnWall())
            slide_ = 0;
    }

private:
    fx12 slide_ = 0;
};
