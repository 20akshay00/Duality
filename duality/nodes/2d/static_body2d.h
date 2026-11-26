// StaticBody2D: a body that never moves by itself: walls, floors, bricks
// (physics_body2d.h; docs/physics.html).

#pragma once

#include "duality/nodes/2d/physics_body2d.h"

/// A body that doesn't move by itself: walls, floors, platforms.
class StaticBody2D : public PhysicsBody2D
{
    DL_NODE(StaticBody2D, PhysicsBody2D)
};
