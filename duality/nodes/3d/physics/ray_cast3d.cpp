#include "duality/nodes/3d/physics/ray_cast3d.h"

#include "duality/core/assert.h"
#include "duality/nodes/tree/scene_tree.h"

DL_TYPE(RayCast3D,
        DL_FIELD(targetPosition),
        DL_FIELD(mask),
        DL_FIELD(enabled),
        DL_FIELD(collideWithBodies),
        DL_FIELD(collideWithAreas),
        DL_FIELD(hitFromInside),
        DL_FIELD(excludeParent));

void RayCast3D::forceRaycastUpdate()
{
    DL_ASSERT(isInsideTree(), "'%s': a RayCast3D outside the tree", name());
    PhysicsServer3D &server = tree()->physics3d();
    step_ = server.step();
    hit_ = {};
    if (!enabled)
        return;
    const Transform3D t = parentTransform() * localTransform(); // where it is now
    RayQuery3D q;
    q.from = t.origin;
    q.to = t * targetPosition;
    q.mask = mask;
    q.bodies = collideWithBodies;
    q.areas = collideWithAreas;
    q.hitFromInside = hitFromInside;
    if (excludeParent && parent())
        q.exclude = parent()->as<CollisionObject3D>();
    hit_ = server.raycast(q);
}

const PhysicsHit3D &RayCast3D::result()
{
    if (step_ != tree()->physics3d().step())
        forceRaycastUpdate();
    return hit_;
}

bool RayCast3D::isColliding() { return bool(result()); }
CollisionObject3D *RayCast3D::collider() { return result().collider; }
Vector3 RayCast3D::collisionPoint() { return result().point; }
Vector3 RayCast3D::collisionNormal() { return result().normal; }
