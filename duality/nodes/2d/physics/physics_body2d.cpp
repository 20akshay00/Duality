#include "duality/nodes/2d/physics/physics_body2d.h"

#include "duality/core/assert.h"
#include "duality/nodes/tree/scene_tree.h"

DL_TYPE(PhysicsBody2D);

namespace {

// v * t, each component rounded towards zero (fx12 multiplication rounds down,
// which for a negative motion would end a little past the contact).
Vector2 scaledTowardZero(Vector2 v, fx12 t)
{
    auto scale = [&](fx12 c) { return fx12::fromRaw(int32_t(int64_t(c.raw()) * t.raw() / fx12::ONE)); };
    return {scale(v.x), scale(v.y)};
}

} // namespace

KinematicCollision2D PhysicsBody2D::moveAndCollide(Vector2 motion, bool testOnly)
{
    DL_ASSERT(registeredIn_, "'%s': moveAndCollide outside the tree", name());
    DL_ASSERT(shape != CollisionShape::WorldBoundary, "'%s': a world boundary can't move", name());
    const WorldShape me = computeWorldShape();
    const PhysicsHit hit = registeredIn_->castShape(me, shape, motion, mask, this);
    const Vector2 travel = hit ? scaledTowardZero(motion, hit.t) : motion;

    if (!testOnly && travel != Vector2{})
    {
        // The motion is in world pixels; position is in the parent's space.
        const Transform2D &parent = parentTransform();
        position += parent.isTranslation() ? travel : parent.inverse().applyBasis(travel);
        world_ = computeWorldShape(); // later queries this frame see it here
    }

    KinematicCollision2D c;
    if (!hit)
        return c;
    c.collider = hit.collider;
    c.mapCell = hit.mapCell;
    c.normal = hit.normal;
    c.travel = travel;
    c.remainder = motion - travel;
    // The contact: from the centre at contact, back along the normal to the edge.
    const Vector2 centre = me.centre + travel;
    c.position = centre - hit.normal * extentAlong(me, shape, -hit.normal);
    return c;
}
