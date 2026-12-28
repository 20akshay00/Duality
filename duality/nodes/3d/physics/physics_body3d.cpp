#include "duality/nodes/3d/physics/physics_body3d.h"

#include "duality/core/assert.h"
#include "duality/nodes/3d/physics/static_body3d.h"
#include "duality/nodes/servers/physics_server3d.h"

DL_TYPE(PhysicsBody3D);

KinematicCollision3D PhysicsBody3D::moveAndCollide(Vector3 motion, bool testOnly)
{
    DL_ASSERT(registeredIn_, "'%s': moveAndCollide outside the tree", name());
    DL_ASSERT(shape == CollisionShape3D::Sphere || shape == CollisionShape3D::Capsule,
              "'%s': only a Sphere or a Capsule can move (boxes and boundaries stay put)", name());
    const WorldShape me = computeWorldShape();
    const PhysicsHit3D hit = registeredIn_->castShape(me, shape, motion, mask, this);
    const Vector3 travel = hit ? hit.point - me.centre : motion; // rounded towards zero by the cast

    // Later queries this frame see it here, except a StaticBody3D: PhysicsServer3D::carryCharacters finds
    // how far one moved from the shape the last frame left.
    if (!testOnly && is<StaticBody3D>())
        movePositionBy(travel);
    else if (!testOnly)
        moveBy(travel, me);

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

int PhysicsBody3D::piecesNear(Vector3 lo, Vector3 hi, NearPiece *out, int capacity) const
{
    DL_ASSERT(registeredIn_, "'%s': moveAndSlide outside the tree", name());
    return registeredIn_->piecesNear(lo, hi, mask, this, out, capacity);
}

void PhysicsBody3D::movePositionBy(Vector3 travel)
{
    // The motion is in world metres; position is in the parent's space.
    const Transform3D &parent = parentTransform();
    position += parent.basis == Basis{} ? travel : parent.basis.inverse() * travel;
}

void PhysicsBody3D::moveBy(Vector3 travel, const WorldShape &from)
{
    if (travel == Vector3{})
        return;
    movePositionBy(travel);
    // Under a turned parent, the place propagate() will give it, rounding included: carryCharacters takes
    // any difference for a move by something else.
    if (parentTransform().basis != Basis{})
        travel = parentTransform() * position - from.centre;
    // Later queries this frame see it here. Only a sphere or a capsule moves: its centre and core's
    // corners shift, nothing else changes (computing it again costs square roots).
    world_ = from;
    world_.centre += travel;
    for (int i = 0; i < world_.cornerCount; i++)
        world_.corners[i] += travel;
}
