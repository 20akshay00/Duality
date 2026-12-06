#include "duality/nodes/3d/physics/physics_body3d.h"

#include "duality/core/assert.h"
#include "duality/nodes/tree/physics_server3d.h"

DL_TYPE(PhysicsBody3D);

KinematicCollision3D PhysicsBody3D::moveAndCollide(Vector3 motion, bool testOnly)
{
    DL_ASSERT(registeredIn_, "'%s': moveAndCollide outside the tree", name());
    DL_ASSERT(shape == CollisionShape3D::Sphere || shape == CollisionShape3D::Capsule,
              "'%s': only a Sphere or a Capsule can move (boxes and boundaries stay put)", name());
    const WorldShape me = computeWorldShape();
    const PhysicsHit3D hit = registeredIn_->castShape(me, shape, motion, mask, this);
    const Vector3 travel = hit ? hit.point - me.centre : motion; // rounded towards zero by the cast

    if (!testOnly && travel != Vector3{})
    {
        // The motion is in world metres; position is in the parent's space.
        const Transform3D &parent = parentTransform();
        position += parent.basis == Basis{} ? travel : parent.basis.inverse() * travel;
        world_ = computeWorldShape(); // later queries this frame see it here
    }

    KinematicCollision3D c;
    if (!hit)
        return c;
    c.collider = hit.collider;
    c.normal = hit.normal;
    c.travel = travel;
    c.remainder = motion - travel;
    c.position = me.centre + travel - hit.normal * extentAlong(me, shape, -hit.normal);
    return c;
}
