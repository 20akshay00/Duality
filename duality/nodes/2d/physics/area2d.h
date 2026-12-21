// Area2D: a collision object that detects what enters and leaves it, as in Godot
// (it blocks nothing). The overlap pass (nodes/servers/physics_server.h) tells it, each
// frame, about the areas and bodies on a layer in its mask:
//
//     areaEntered / areaExited (Area2D &)     bodyEntered / bodyExited (PhysicsBody2D &)
//
// Its shape, layer and mask: collision_object2d.h. Walkthroughs:
// docs/learning/spawning-signals-collision.html, section 4; docs/learning/physics.html.

#pragma once

#include "duality/nodes/2d/physics/collision_object2d.h"
#include "duality/nodes/object/signal.h"

/// A region that detects areas and bodies entering and leaving it; it blocks nothing (a coin, a
/// trigger, a hitbox).
///
/// Use an area for anything that should notice contact without stopping movement: a coin, a checkpoint,
/// a trigger that starts a cut-scene, an attack's hitbox against an enemy's area. For something solid,
/// use a `StaticBody2D` or a `CharacterBody2D`.
///
/// It reports through signals, once when an overlap starts and once when it ends: `bodyEntered` and
/// `bodyExited` for bodies, `areaEntered` and `areaExited` for other areas. Only objects on a layer in
/// its `mask` are reported, and `mask` starts at 0, so set it. The signals are usually connected in the
/// scene file:
///
///     "connections": [ { "from": ".", "signal": "bodyEntered", "to": ".", "method": "collect" } ]
///
///     void collect(PhysicsBody2D &body) { if (body.is<Walker>()) queueFree(); }
///
/// Overlaps are checked once a frame, after `process()`: each area against every other collision object,
/// so the cost grows with areas times objects. At most 128 pairs can overlap at once (raise it with
/// `-DDL_OVERLAPS=...` in the Makefile). Areas don't detect the tiles of a `TileMapLayer` yet.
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
