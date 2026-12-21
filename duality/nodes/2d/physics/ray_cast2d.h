// RayCast2D: a ray from the node to targetPosition (in its own space, so it turns
// and scales with it), asking the PhysicsServer what it hits (Godot's RayCast2D).
// Walkthrough: docs/learning/physics.html.
//
//     if (ray->isColliding()) aim->position = ray->collisionPoint();
//
// The answer is worked out when first asked in a frame (and kept for the rest of
// it); forceRaycastUpdate() asks again now (after moving the ray, say).

#pragma once

#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/servers/physics_server.h"

/// A ray from the node to targetPosition, reporting the first thing it hits.
///
/// Use it to ask what lies in a direction from a fixed place on a node: the ground ahead of an enemy's
/// feet, a line of sight, an aiming guide. It hits bodies and tile layers by default, and areas with
/// `collideWithAreas`; `mask` picks the layers, and `excludeParent` keeps a player's ray from seeing the
/// player. To move a shape and stop at what it hits, use a body's `moveAndCollide()` instead.
///
/// `targetPosition` is in the node's own space, so the ray turns and scales with the node. Read the
/// answer with `isColliding()`, `collider()`, `collisionPoint()`, `collisionNormal()`, and
/// `colliderMapCell()` for a tile:
///
///     if (!floorAhead->isColliding())   // no ground in front of the feet
///         velocity.x = -velocity.x;     // turn round at the ledge
///
/// The answer is worked out the first time it is read in a frame and kept for the rest of that frame,
/// so reading it several times costs one cast. After moving the ray or changing its settings within the
/// frame, `forceRaycastUpdate()` casts again. Each cast looks at every collision object in the scene,
/// but only at the tiles along its path.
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
