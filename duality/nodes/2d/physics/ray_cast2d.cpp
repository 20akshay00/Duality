#include "duality/nodes/2d/physics/ray_cast2d.h"

#include "duality/core/assert.h"
#include "duality/nodes/tree/scene_tree.h"

DL_TYPE(RayCast2D,
        DL_FIELD(targetPosition),
        DL_FIELD(mask),
        DL_FIELD(enabled),
        DL_FIELD(collideWithBodies),
        DL_FIELD(collideWithAreas),
        DL_FIELD(hitFromInside),
        DL_FIELD(excludeParent));

void RayCast2D::forceRaycastUpdate()
{
    DL_ASSERT(isInsideTree(), "'%s': a RayCast2D outside the tree", name());
    PhysicsServer &server = tree()->physics();
    step_ = server.step();
    hit_ = {};
    if (!enabled)
        return;
    const Transform2D t = parentTransform() * localTransform(); // where it is now
    RayQuery q;
    q.from = t.origin;
    q.to = t * targetPosition;
    q.mask = mask;
    q.bodies = collideWithBodies;
    q.areas = collideWithAreas;
    q.hitFromInside = hitFromInside;
    if (excludeParent && parent())
        q.exclude = parent()->as<CollisionObject2D>();
    hit_ = server.raycast(q);
}

const PhysicsHit &RayCast2D::result()
{
    if (step_ != tree()->physics().step())
        forceRaycastUpdate();
    return hit_;
}

bool RayCast2D::isColliding() { return bool(result()); }
Node2D *RayCast2D::collider() { return result().collider; }
MapCell RayCast2D::colliderMapCell() { return result().mapCell; }
Vector2 RayCast2D::collisionPoint() { return result().point; }
Vector2 RayCast2D::collisionNormal() { return result().normal; }
