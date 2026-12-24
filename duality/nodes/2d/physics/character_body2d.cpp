#include "duality/nodes/2d/physics/character_body2d.h"

#include "duality/core/assert.h"
#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/2d/physics/static_body2d.h"

DL_TYPE(CharacterBody2D,
        DL_FIELD(velocity),
        DL_FIELD(upDirection),
        DL_ANGLE(floorMaxAngle),
        DL_FIELD(floorStopOnSlope),
        DL_FIELD(floorSnapLength),
        DL_FIELD(platformOnLeave));

bool CharacterBody2D::moveAndSlide()
{
    const bool wasOnFloor = onFloor_;
    onFloor_ = onWall_ = onCeiling_ = false;
    floorNormal_ = {};
    slideCount_ = 0;
    slid_ = true;
    floor_ = nullptr;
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
            floor_ = c.collider->as<StaticBody2D>();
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
            floor_ = below.collider->as<StaticBody2D>();
        }
    }

    // Off a moving platform: its speed goes along, from this frame on (nothing carries the body now).
    if (wasOnFloor && !onFloor_ && platformOnLeave != PlatformOnLeave::DoNothing)
    {
        Vector2 kept = platformVelocity_;
        if (platformOnLeave == PlatformOnLeave::AddUpward && kept.dot(upDirection) < 0)
            kept = kept.slide(upDirection);
        velocity += kept;
        if (kept != Vector2{})
            moveAndCollide(kept);
    }
    return slideCount_ > 0;
}

const KinematicCollision2D &CharacterBody2D::slideCollision(int i) const
{
    DL_ASSERT(i >= 0 && i < slideCount_, "'%s': slideCollision(%d) of %d", name(), i, slideCount_);
    return slides_[i];
}
