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

class RayCast2D : public Node2D
{
    DL_NODE(RayCast2D, Node2D)

public:
    Vector2 targetPosition{0, 50};
    int mask = 1;
    bool enabled = true;
    bool collideWithBodies = true, collideWithAreas = false;
    bool hitFromInside = false;
    bool excludeParent = true; // ignore the collision object it is attached to

    bool isColliding();
    Node2D *collider();   // a CollisionObject2D or a TileMapLayer
    MapCell colliderMapCell(); // the tile's cell, when the collider is a TileMapLayer
    Vector2 collisionPoint();  // world pixels
    Vector2 collisionNormal();
    void forceRaycastUpdate();

private:
    const PhysicsHit &result();
    PhysicsHit hit_;
    uint32_t step_ = UINT32_MAX; // the server's frame when hit_ was found
};
