#pragma once

#include "duality/nodes/2d/physics/static_body2d.h"

/// A piece of scenery that something backstage moves: the cloud and the gate.
class Scenery : public StaticBody2D
{
    DL_NODE(Scenery, StaticBody2D)

public:
    /// How far it goes when it is moved all the way, in pixels.
    Vector2 travel;

    void ready() override { start_ = position; }

    /// Moves it to a part of its way: 0 is where it starts, 1 all the way (connected to a crank or a rope).
    void moveTo(fx12 part) { position = start_ + travel * part; }

private:
    Vector2 start_;
};
