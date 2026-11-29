// RayCast2D: a ray from the node to targetPosition (in its own space, so it turns
// and scales with it), asking the PhysicsServer what it hits (Godot's RayCast2D).
// Walkthrough: docs/physics.html.
//
//     if (ray->isColliding()) aim->position = ray->collisionPoint();
//
// The answer is worked out when first asked in a frame (and kept for the rest of
// it); forceRaycastUpdate() asks again now (after moving the ray, say).

#pragma once

#include "duality/nodes/2d/node2d.h"
#include "duality/nodes/tree/physics_server.h"

/// A ray from the node to targetPosition, reporting the first thing it hits.
///
/// Asked once per frame when read (isColliding(), collider(), collisionPoint()); it turns and scales
/// with the node.
class RayCast2D : public Node2D
{
    DL_NODE(RayCast2D, Node2D)

public:
    /// Where the ray ends, in the node's space, in pixels.
    Vector2 targetPosition{0, 50};
    /// The physics layers it hits (bits).
    /// @flags layers
    int mask = 1;
    /// Whether it looks for hits.
    bool enabled = true;
    /// What it hits: bodies (and tile layers), areas, or both.
    bool collideWithBodies = true, collideWithAreas = false;
    /// Whether a ray that starts inside a shape hits it (at its start).
    bool hitFromInside = false;
    /// Ignore the collision object it is a child of (a player's ray doesn't see the player).
    bool excludeParent = true; // ignore the collision object it is attached to

    /// Whether the ray hits something this frame.
    ///
    /// Worked out when first asked in a frame and kept for the rest of it; the node must be in the tree.
    bool isColliding();
    /// The first thing the ray hits: a CollisionObject2D or a TileMapLayer; null if nothing.
    Node2D *collider();
    /// The cell of the tile it hits, when collider() is a TileMapLayer.
    MapCell colliderMapCell();
    /// Where the ray hits, in world pixels.
    Vector2 collisionPoint();
    /// The surface direction (length 1) where the ray hits, pointing back towards the ray's start.
    Vector2 collisionNormal();
    /// Casts the ray again now, from where the node is: after moving it or changing its settings
    /// within the frame.
    void forceRaycastUpdate();

private:
    const PhysicsHit &result();
    PhysicsHit hit_;
    uint32_t step_ = UINT32_MAX; // the server's frame when hit_ was found
};
