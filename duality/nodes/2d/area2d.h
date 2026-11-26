// Area2D: a collision object that detects what enters and leaves it, as in Godot
// (it blocks nothing). The overlap pass (nodes/tree/physics_server.h) tells it, each
// frame, about the areas and bodies on a layer in its mask:
//
//     areaEntered / areaExited (Area2D &)     bodyEntered / bodyExited (PhysicsBody2D &)
//
// Its shape, layer and mask: collision_object2d.h. Walkthroughs:
// docs/spawning-signals-collision.html, section 4; docs/physics.html.

#pragma once

#include "duality/nodes/2d/collision_object2d.h"
#include "duality/nodes/object/signal.h"

/// A region that detects areas and bodies entering and leaving it; it blocks nothing (a coin, a
/// trigger, a hitbox).
class Area2D : public CollisionObject2D
{
    DL_NODE(Area2D, CollisionObject2D)

public:
    Area2D() { detects_ = true; }

    /// An area on a layer in this one's mask started (areaEntered) or stopped (areaExited) overlapping
    /// it.
    Signal<Area2D &> areaEntered, areaExited;
    /// A body on a layer in this area's mask started (bodyEntered) or stopped (bodyExited) overlapping
    /// it.
    Signal<PhysicsBody2D &> bodyEntered, bodyExited; // bodies on a layer in its mask
};
