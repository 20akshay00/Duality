#include "duality/nodes/2d/physics_body2d.h"

#include "duality/core/assert.h"
#include "duality/nodes/tree/scene_tree.h"

DL_TYPE(PhysicsBody2D);
DL_TYPE(StaticBody2D);
DL_TYPE(CharacterBody2D,
        DL_FIELD(velocity),
        DL_FIELD(upDirection),
        DL_ANGLE(floorMaxAngle));

KinematicCollision2D PhysicsBody2D::moveAndCollide(Vector2 motion, bool testOnly)
{
    DL_ASSERT(registeredIn_, "'%s': moveAndCollide outside the tree", name());
    DL_ASSERT(shape != CollisionShape::WorldBoundary, "'%s': a world boundary can't move", name());
    const WorldShape me = computeWorldShape();
    const PhysicsHit hit = registeredIn_->castShape(me, shape, motion, mask, this);
    const Vector2 travel = hit ? motion * hit.t : motion;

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
    c.normal = hit.normal;
    c.travel = travel;
    c.remainder = motion - travel;
    // The contact: from the centre at contact, back along the normal to the edge.
    const Vector2 centre = me.centre + travel;
    c.position = shape == CollisionShape::Circle ? centre - hit.normal * me.radius
                                                 : centre - Vector2{hit.normal.x * me.half.x, hit.normal.y * me.half.y};
    return c;
}

bool CharacterBody2D::moveAndSlide()
{
    onFloor_ = onWall_ = onCeiling_ = false;
    floorNormal_ = {};
    slideCount_ = 0;
    const fx12 floorCos = cosFx(floorMaxAngle);
    Vector2 motion = velocity;
    while (slideCount_ < MAX_SLIDES && motion != Vector2{})
    {
        const KinematicCollision2D c = moveAndCollide(motion);
        if (!c)
            break;
        slides_[slideCount_++] = c;
        const fx12 up = c.normal.dot(upDirection);
        if (upDirection != Vector2{} && up >= floorCos)
        {
            onFloor_ = true;
            floorNormal_ = c.normal;
        }
        else if (upDirection != Vector2{} && -up >= floorCos)
            onCeiling_ = true;
        else
            onWall_ = true;
        // Keep going along the surface with what's left; the velocity loses its
        // part into the surface (landing stops a fall; a wall stops a run).
        motion = c.remainder.slide(c.normal);
        if (velocity.dot(c.normal) < 0)
            velocity = velocity.slide(c.normal);
    }
    return slideCount_ > 0;
}

const KinematicCollision2D &CharacterBody2D::slideCollision(int i) const
{
    DL_ASSERT(i >= 0 && i < slideCount_, "'%s': slideCollision(%d) of %d", name(), i, slideCount_);
    return slides_[i];
}
