// A firefly (scenes/lantern.scene.json): circles its home. Its light is a sprite drawn as a
// window (Sprite2D asWindow, child "Light"), so where it flies the cave's hidden murals show
// (the ScreenWindow with shape Sprites); its body is a plain sprite (child "Glow").

#pragma once

#include "look.h"

#include "duality/core/math/scalar/trig.h"

/// Circles its home point, slowly, a little differently from every other firefly.
class Firefly : public Node2D
{
    DL_NODE(Firefly, Node2D)

public:
    /// How far from home it flies, in pixels.
    int radius = 40;
    /// How fast it circles: binary radians per frame (32768 a turn).
    int speed = 200;

    void ready() override { home_ = position; }

    void process() override
    {
        t_ = (t_ + speed) & 0x7FFF;
        const int wobble = (t_ * 3) & 0x7FFF;
        position = home_ + Vector2{cosFx(t_) * radius, sinFx(t_) * radius / 2 + sinFx(wobble) * 6};
    }

private:
    Vector2 home_;
    int t_ = 0;
};
