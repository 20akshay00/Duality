// RayCast3D: a ray from the node to targetPosition (in its own space, so it turns and scales with
// it), asking the PhysicsServer3D what it hits (Godot's RayCast3D). The answer is worked out when
// first asked in a frame (and kept for the rest of it); forceRaycastUpdate() asks again now.

#pragma once

#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/servers/physics_server3d.h"

/// A 3D ray from the node to targetPosition, reporting the first thing it hits.
///
/// Use it to ask what lies in a direction from a fixed place on a node: the ground under a character's
/// feet, a line of sight, where a shot lands. It hits bodies by default, and areas with
/// `collideWithAreas`; `mask` picks the layers, and `excludeParent` keeps a player's ray from seeing the
/// player.
///
/// `targetPosition` is in the node's own space, so the ray turns and scales with the node. Read the
/// answer with `isColliding()`, `collider()`, `collisionPoint()` and `collisionNormal()`:
///
///     if (ground->isColliding()) shadow->position = ground->collisionPoint();
///
/// The answer is worked out the first time it is read in a frame and kept for the rest of that frame.
/// After moving the ray within the frame, `forceRaycastUpdate()` casts again. A ray must be under 64 m.
class RayCast3D : public Node3D
{
    DL_NODE(RayCast3D, Node3D)

public:
    /// Where the ray ends, in the node's space, in metres (under 64 m from the node).
    Vector3 targetPosition{0, -1, 0};
    /// The physics layers it hits (bits).
    /// @flags layers
    int mask = 1;
    /// Whether it looks for hits.
    bool enabled = true;
    /// What it hits: bodies, areas, or both.
    bool collideWithBodies = true, collideWithAreas = false;
    /// Whether a ray that starts inside a shape hits it (at its start).
    bool hitFromInside = false;
    /// Ignore the collision object it is a child of (a player's ray doesn't see the player).
    bool excludeParent = true;

    /// Whether the ray hits something this frame.
    ///
    /// Worked out when first asked in a frame and kept for the rest of it; the node must be in the tree.
    bool isColliding();
    /// The first thing the ray hits; null if nothing.
    CollisionObject3D *collider();
    /// Where the ray hits, in world metres.
    Vector3 collisionPoint();
    /// The surface direction (length 1) where the ray hits, pointing back towards the ray's start.
    Vector3 collisionNormal();
    /// Casts the ray again now, from where the node is: after moving it or changing its settings within
    /// the frame.
    void forceRaycastUpdate();

private:
    const PhysicsHit3D &result();
    PhysicsHit3D hit_;
    uint32_t step_ = UINT32_MAX; // the server's frame when hit_ was found
};
