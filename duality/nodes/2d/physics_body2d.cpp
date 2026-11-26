#include "duality/nodes/2d/physics_body2d.h"

#include "duality/core/assert.h"
#include "duality/nodes/tree/scene_tree.h"

DL_TYPE(PhysicsBody2D);
DL_TYPE(StaticBody2D);
DL_TYPE(CharacterBody2D,
        DL_FIELD(velocity),
        DL_FIELD(upDirection),
        DL_ANGLE(floorMaxAngle),
        DL_FIELD(floorStopOnSlope),
        DL_FIELD(floorSnapLength));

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

bool CharacterBody2D::moveAndSlide()
{
    const bool wasOnFloor = onFloor_;
    onFloor_ = onWall_ = onCeiling_ = false;
    floorNormal_ = {};
    slideCount_ = 0;
    const fx12 floorCos = cosFx(floorMaxAngle);
    const bool hasUp = upDirection != Vector2{};
    // A velocity straight down: gravity alone, nothing pushing sideways.
    const bool straightDown = hasUp && velocity.cross(upDirection) == 0 && velocity.dot(upDirection) < 0;
    Vector2 motion = velocity;
    while (slideCount_ < MAX_SLIDES && motion != Vector2{})
    {
        const KinematicCollision2D c = moveAndCollide(motion);
        if (!c)
            break;
        slides_[slideCount_++] = c;
        const fx12 up = c.normal.dot(upDirection);
        if (hasUp && up >= floorCos)
        {
            onFloor_ = true;
            floorNormal_ = c.normal;
            if (floorStopOnSlope && straightDown)
            {
                // Standing (or landing) with nothing but gravity: stop here, rather
                // than slide what's left of the fall down the slope.
                velocity = {};
                break;
            }
        }
        else if (hasUp && -up >= floorCos)
            onCeiling_ = true;
        else
            onWall_ = true;
        // Keep going along the surface with what's left; the velocity loses its
        // part into the surface (landing stops a fall; a wall stops a run).
        motion = c.remainder.slide(c.normal);
        if (velocity.dot(c.normal) < 0)
            velocity = velocity.slide(c.normal);
    }

    // Snap: on the floor last frame, not now, and not moving up: is there floor just
    // below? (Walking down a slope or off a small step.)
    if (wasOnFloor && !onFloor_ && hasUp && floorSnapLength > 0 && velocity.dot(upDirection) <= 0)
    {
        const KinematicCollision2D below = moveAndCollide(-upDirection * floorSnapLength, true);
        if (below && below.normal.dot(upDirection) >= floorCos)
        {
            moveAndCollide(below.travel);
            onFloor_ = true;
            floorNormal_ = below.normal;
        }
    }
    return slideCount_ > 0;
}

const KinematicCollision2D &CharacterBody2D::slideCollision(int i) const
{
    DL_ASSERT(i >= 0 && i < slideCount_, "'%s': slideCollision(%d) of %d", name(), i, slideCount_);
    return slides_[i];
}
