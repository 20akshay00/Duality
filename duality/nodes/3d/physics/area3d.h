// Area3D: a 3D collision object that detects what enters and leaves it, as Area2D does in 2D (it
// blocks nothing). The overlap pass (nodes/servers/physics_server3d.h) tells it, each frame, about the
// areas and bodies on a layer in its mask.

#pragma once

#include "duality/nodes/3d/physics/collision_object3d.h"
#include "duality/nodes/object/signal.h"

class PhysicsBody3D;

/// A region of 3D space that detects areas and bodies entering and leaving it; it blocks nothing (a
/// pickup, a trigger, a hitbox).
///
/// Use an area for anything that should notice contact without stopping movement: a coin, a checkpoint,
/// a trigger that opens a door. For something solid, use a `StaticBody3D`.
///
/// It reports through signals, once when an overlap starts and once when it ends: `bodyEntered` and
/// `bodyExited` for bodies, `areaEntered` and `areaExited` for other areas. Only objects on a layer in
/// its `mask` are reported, and `mask` starts at 0, so set it. Overlaps are checked once a frame, after
/// `process()`: each area against every other 3D collision object. At most 128 pairs can overlap at
/// once (raise it in Project Settings > Engine limits > Overlapping pairs).
class Area3D : public CollisionObject3D
{
    DL_NODE(Area3D, CollisionObject3D)

public:
    Area3D() { detects_ = true; }

    /// An area on a layer in this one's mask started (areaEntered) or stopped (areaExited) overlapping
    /// it.
    Signal<Area3D &> areaEntered, areaExited;
    /// A body on a layer in this area's mask started (bodyEntered) or stopped (bodyExited) overlapping
    /// it.
    Signal<PhysicsBody3D &> bodyEntered, bodyExited;
};
