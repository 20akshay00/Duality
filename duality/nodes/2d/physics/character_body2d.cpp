#include "duality/nodes/2d/physics/character_body2d.h"

#include "duality/core/assert.h"
#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/2d/physics/static_body2d.h"
#include "duality/nodes/tree/pausing.h"
#include "duality/nodes/tree/scene_tree.h"

#include <algorithm>

DL_TYPE(CharacterBody2D,
        DL_FIELD(velocity),
        DL_FIELD(upDirection),
        DL_ANGLE(floorMaxAngle),
        DL_FIELD(floorStopOnSlope),
        DL_FIELD(floorSnapLength),
        DL_FIELD(platformOnLeave),
        DL_FIELD(pushStrength),
        DL_FIELD(weight));

namespace {

// The part of a push's speed that `strength` gives to a row of characters.
fx12 pushShare(fx12 strength, fx12 weight) { return strength >= weight ? fx12(1) : strength / weight; }

} // namespace

bool CharacterBody2D::moveAndSlide()
{
    // A crate it stands on may have moved already this frame.
    followed_ = floor_ && onFloor_ ? tree()->physics().follow(*this) : Vector2{};
    const bool wasOnFloor = onFloor_;
    onFloor_ = onWall_ = onCeiling_ = false;
    floorNormal_ = {};
    slideCount_ = 0;
    slid_ = true;
    pushedMotion_ = {};
    floor_ = nullptr;
    const fx12 floorCos = cosFx(floorMaxAngle);
    const bool hasUp = upDirection != Vector2{};
    // A velocity straight down: gravity alone, nothing pushing sideways.
    const bool straightDown = hasUp && velocity.cross(upDirection) == 0 && velocity.dot(upDirection) < 0;
    Vector2 motion = velocity;
    const Node2D *pushed = nullptr; // the last one pushed this frame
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
            standOn(c.collider);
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
        {
            onWall_ = true;
            if (c.collider == pushed)
            {
                // What rounding leaves of the way to it: the push has taken its part of the velocity already.
                motion = c.remainder.slide(c.normal);
                continue;
            }
            if (pushStrength > 0)
            {
                const Vector2 room = pushAhead(c);
                if (room != Vector2{})
                {
                    // Into the room it made and along the surface, through this loop again: on a slope the
                    // floor turns that motion too. The velocity keeps the part that got through.
                    const fx12 into = -c.remainder.dot(c.normal), speed = -velocity.dot(c.normal);
                    velocity = velocity.slide(c.normal) - c.normal * (speed * (-room.dot(c.normal) / into));
                    motion = c.remainder.slide(c.normal) + room;
                    pushed = c.collider;
                    continue;
                }
            }
        }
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
            standOn(below.collider);
        }
    }

    // Off a moving platform: its speed goes along, from this frame on (nothing carries the body now).
    if (wasOnFloor && !onFloor_ && platformOnLeave != PlatformOnLeave::DoNothing)
    {
        Vector2 kept = platformVelocity_;
        if (platformOnLeave == PlatformOnLeave::AddUpward && kept.dot(upDirection) < 0)
            kept = kept.slide(upDirection);
        velocity += kept;
        if (kept != followed_)
            moveAndCollide(kept - followed_);
    }
    return slideCount_ > 0;
}

void CharacterBody2D::standOn(Node2D *collider)
{
    floor_ = collider->as<StaticBody2D>();
    const CharacterBody2D *crate = floor_ ? nullptr : collider->as<CharacterBody2D>();
    if (!crate || crate->weight <= 0)
        return;
    floor_ = crate;
    floorAt_ = crate->worldShape().centre;
}

bool CharacterBody2D::canBePushed() const { return weight > 0 && pausing::runs(*this); }

Vector2 CharacterBody2D::pushAhead(const KinematicCollision2D &c)
{
    CharacterBody2D *other = c.collider->as<CharacterBody2D>();
    const fx12 into = -c.remainder.dot(c.normal);
    if (!other || !other->canBePushed() || into.raw() < 16) // under 1/256 px: what sliding along it leaves
        return {};
    const Vector2 gone = other->pushAlong(c.normal * -into, pushStrength, 0, MAX_PUSHED);
    const fx12 room = std::min(into, -gone.dot(c.normal));
    return room > 0 ? c.normal * -room : Vector2{};
}

Vector2 CharacterBody2D::pushAlong(Vector2 motion, fx12 strength, fx12 weightBefore, int left)
{
    const fx12 row = weightBefore + weight, share = pushShare(strength, row);
    const Vector2 from = currentShape().centre;
    Vector2 step = motion * share;
    constexpr int MOVES = 3; // up a slope, against the next one
    for (int i = 0; i < MOVES && step != Vector2{}; i++)
    {
        // Those standing on it don't hold it back: they follow (PhysicsServer::follow).
        const WorldShape me = currentShape();
        const PhysicsHit hit =
            tree()->physics().castShape(me, shape, step, mask, this, true, false, nullptr, /*passRiders=*/true);
        const Vector2 travel = hit ? step.scaledTowardZero(hit.t) : step;
        if (travel != Vector2{})
            moveBy(travel);
        if (!hit)
            break;
        const Vector2 rest = step - travel;
        if (upDirection != Vector2{} && hit.normal.dot(upDirection) >= cosFx(floorMaxAngle))
        {
            step = rest.slide(hit.normal);
            continue;
        }
        // The next in the row gets the rest at the share of the heavier row, and this one follows it.
        CharacterBody2D *next = hit.collider->as<CharacterBody2D>();
        const fx12 into = -rest.dot(hit.normal);
        if (left > 1 && next && next->canBePushed() && into > 0)
        {
            const Vector2 gone = next->pushAlong(hit.normal * -(into / share), strength, row, left - 1);
            const fx12 room = std::min(into, -gone.dot(hit.normal));
            if (room > 0)
                moveAndCollide(hit.normal * -room);
        }
        break;
    }
    pushedMotion_ = currentShape().centre - from;
    return pushedMotion_;
}

const KinematicCollision2D &CharacterBody2D::slideCollision(int i) const
{
    DL_ASSERT(i >= 0 && i < slideCount_, "'%s': slideCollision(%d) of %d", name(), i, slideCount_);
    return slides_[i];
}
