#include "duality/core/math/scalar/intrinsics.h"
DL_ARM_FILE // the push-out loop: 64-bit dot products

#include "duality/nodes/3d/physics/character_body3d.h"

#include "duality/core/assert.h"
#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/3d/physics/static_body3d.h"
#include "duality/nodes/servers/physics_server3d.h"

#include <algorithm>
#include <initializer_list> // for (v : {&a, &b})

DL_TYPE(CharacterBody3D,
        DL_FIELD(velocity),
        DL_FIELD(upDirection),
        DL_ANGLE(floorMaxAngle),
        DL_FIELD(floorStopOnSlope),
        DL_FIELD(floorSnapLength),
        DL_FIELD(platformOnLeave));

namespace {

// A push counts as a contact only past this depth (fx12 raw, about 0.5 mm): rounding leaves a body
// sliding along a wall a step or so inside it, and that must not read as running into it.
constexpr int32_t TOUCH_DEPTH = 2;
// Times over everything near the body per step; pushes out of one piece rarely put it into another.
constexpr int PASSES = 4;
constexpr fx12 CRUSH_DEPTH = 0.02; // into what pushes it: well past what a frame of gravity presses in

// Goes over the pieces that the segment c - axis .. c + axis, grown by `radius`, overlaps, until none is left
// or PASSES times. onPush(piece, push) moves c out.
template <class OnPush>
void pushOutOfPieces(const NearPiece *pieces, int count, const Vector3 &c, Vector3 axis, fx12 radius, OnPush onPush)
{
    using Object = CollisionObject3D;
    // A mesh's triangles share one segment taken into its metres, until the body moves.
    const Object *meshOf = nullptr;
    Vector3 meshAt;
    Object::MeshSegment inMesh{};
    for (int pass = 0; pass < PASSES; pass++)
    {
        bool moved = false;
        for (int i = 0; i < count; i++)
        {
            const Object &o = *pieces[i].object;
            PushOut push;
            bool hit;
            if (o.shape == CollisionShape3D::Mesh)
            {
                if (&o != meshOf || c != meshAt)
                    inMesh = Object::toMeshSpace(o.worldShape(), c - axis, c + axis, radius), meshOf = &o, meshAt = c;
                hit = Object::pushOutOfMesh(o.worldShape(), pieces[i].triangle, inMesh, push);
            }
            else
                hit = Object::pushOut(o.worldShape(), o.shape, pieces[i].triangle, c - axis, c + axis, radius, push);
            if (!hit || push.depth <= 0)
                continue;
            moved = true;
            onPush(pieces[i], push);
        }
        if (!moved)
            break;
    }
}

// Steps of at most half the radius, so no step carries the body through a wall.
int stepsFor(Vector3 motion, fx12 radius)
{
    return 1 + (motion.length().raw() - 1) / std::max(radius.raw() / 2, int32_t(1));
}

// The world box round a body moving from one centre to another, grown by `grow`.
struct SweptBox
{
    Vector3 lo, hi;
    SweptBox(Vector3 from, Vector3 to, Vector3 axis, fx12 grow)
    {
        const Vector3 reach = Vector3{abs(axis.x), abs(axis.y), abs(axis.z)} + Vector3{grow, grow, grow};
        lo = Vector3{std::min(from.x, to.x), std::min(from.y, to.y), std::min(from.z, to.z)} - reach;
        hi = Vector3{std::max(from.x, to.x), std::max(from.y, to.y), std::max(from.z, to.z)} + reach;
    }
};

} // namespace

bool CharacterBody3D::moveAndSlide()
{
    const bool wasOnFloor = onFloor_;
    onFloor_ = onWall_ = onCeiling_ = false;
    floorNormal_ = {};
    slideCount_ = 0;
    slid_ = true;
    floor_ = nullptr;
    CollisionObject3D *floorObject = nullptr;
    const fx12 floorCos = cosFx(floorMaxAngle);
    const bool hasUp = upDirection != Vector3{};
    // A velocity straight down: gravity alone, nothing pushing sideways.
    const bool straightDown =
        hasUp && velocity.cross(upDirection) == Vector3{} && velocity.dot(upDirection) < 0;

    // Move first, then push out of what it overlaps (segment_push_out.h). Everything it could touch this
    // frame is found once: the box round the whole move, grown by the body, a push and the snap.
    const WorldShape start = currentShape();
    const fx12 radius = start.radius;
    const Vector3 axis = start.halfAxis; // zero for a sphere
    Vector3 centre = start.centre;
    const SweptBox box(centre, centre + velocity, axis, radius * 2 + floorSnapLength);
    NearPiece pieces[DL_NEAR_PIECES];
    const int count = piecesNear(box.lo, box.hi, pieces, DL_NEAR_PIECES);

    Vector3 rest = velocity; // the motion still to do this frame
    bool stopped = false;

    // A push deeper than TOUCH_DEPTH: sorted into floor, wall or ceiling, recorded once per surface, and
    // the velocity and the rest of the motion lose their part into it.
    auto contact = [&](const NearPiece &piece, const PushOut &push) {
        const fx12 up = push.normal.dot(upDirection);
        const bool isFloor = hasUp && up >= floorCos;
        if (isFloor)
        {
            onFloor_ = true;
            floorNormal_ = push.normal;
            floorObject = piece.object;
        }
        else if (hasUp && -up >= floorCos)
            onCeiling_ = true;
        else
            onWall_ = true;
        // One contact per surface: each step pushes out of the same floor again.
        bool known = false;
        for (int k = 0; k < slideCount_; k++)
            known = known || (slides_[k].collider == piece.object && slides_[k].normal == push.normal);
        if (!known && slideCount_ < MAX_SLIDES)
        {
            KinematicCollision3D &c = slides_[slideCount_++];
            c.collider = piece.object;
            c.normal = push.normal;
            c.position = push.point;
            c.travel = centre - start.centre;
            c.remainder = rest;
        }
        if (isFloor && floorStopOnSlope && straightDown)
        {
            // Standing (or landing) with nothing but gravity: stop here, rather than slide what's left
            // of the fall down the slope.
            velocity = rest = {};
            stopped = true;
            return;
        }
        if (isFloor && floorStopOnSlope)
        {
            // The part pressing down into the floor ends there; only the sideways part follows the slope.
            // Slid whole, gravity became speed down the slope, which a game easing its velocity keeps: the
            // character crept downhill standing still (a remainder of a raw unit spoils straightDown).
            for (Vector3 *v : {&rest, &velocity})
            {
                const fx12 down = v->dot(upDirection);
                if (down < 0)
                    *v -= upDirection * down;
                if (v->dot(push.normal) < 0)
                    *v = v->slide(push.normal);
            }
            return;
        }
        if (rest.dot(push.normal) < 0)
            rest = rest.slide(push.normal);
        if (velocity.dot(push.normal) < 0)
            velocity = velocity.slide(push.normal);
    };

    // Pushes the body at `c` out of every piece, a few passes over them. Each push deeper than
    // TOUCH_DEPTH is a contact, or, for the snap's look below (snapFloor set), only a floor
    // noted there. With floorStopOnSlope a floor lifts the body straight up, rather than pushing it along
    // its normal and so a little down the slope each frame.
    struct FloorBelow
    {
        Vector3 normal;
        CollisionObject3D *object = nullptr;
    };
    auto pushOutAll = [&](Vector3 &c, FloorBelow *snapFloor) {
        pushOutOfPieces(pieces, count, c, axis, radius, [&](const NearPiece &piece, const PushOut &push) {
            const fx12 up = hasUp ? push.normal.dot(upDirection) : fx12(0);
            const bool isFloor = hasUp && up >= floorCos;
            c += floorStopOnSlope && isFloor ? upDirection * (push.depth / up) : push.normal * push.depth;
            if (push.depth.raw() <= TOUCH_DEPTH)
                return;
            if (!snapFloor)
                contact(piece, push);
            else if (isFloor)
                *snapFloor = {push.normal, piece.object};
        });
    };

    const int steps = stepsFor(rest, radius);
    for (int s = 0; s < steps && !stopped; s++)
    {
        const Vector3 step = rest / (steps - s);
        centre += step;
        rest -= step;
        pushOutAll(centre, nullptr);
    }

    // Snap: on the floor last frame, not now, and not moving up: is there floor just below? (Walking
    // down a slope or off a small step.) Look floorSnapLength down and push back up out of it.
    if (wasOnFloor && !onFloor_ && hasUp && floorSnapLength > 0 && velocity.dot(upDirection) <= 0)
    {
        Vector3 probe = centre - upDirection * floorSnapLength;
        FloorBelow below;
        pushOutAll(probe, &below);
        if (below.object && (probe - centre).dot(upDirection) <= 0)
        {
            centre = probe;
            onFloor_ = true;
            floorNormal_ = below.normal;
            floorObject = below.object;
        }
    }
    moveBy(centre - start.centre, start);
    if (floorObject)
        floor_ = floorObject->as<StaticBody3D>();

    // Off a moving platform: its speed goes along, from this frame on (nothing carries the body now).
    if (wasOnFloor && !onFloor_ && platformOnLeave != PlatformOnLeave::DoNothing && platformVelocity_ != Vector3{})
    {
        Vector3 kept = platformVelocity_;
        if (platformOnLeave == PlatformOnLeave::AddUpward && kept.dot(upDirection) < 0)
            kept = kept.slide(upDirection);
        velocity += kept;
        if (kept != Vector3{})
            moveAndCollide(kept);
    }
    return slideCount_ > 0;
}

Vector3 CharacterBody3D::shove(Vector3 motion, const CollisionObject3D &mover)
{
    if (motion == Vector3{})
        return {};
    const WorldShape start = currentShape();
    const Vector3 axis = start.halfAxis;
    const SweptBox box(start.centre, start.centre + motion, axis, start.radius * 2);
    NearPiece pieces[DL_NEAR_PIECES];
    const int found = piecesNear(box.lo, box.hi, pieces, DL_NEAR_PIECES);
    int count = 0;
    for (int i = 0; i < found; i++)
        if (pieces[i].object != &mover)
            pieces[count++] = pieces[i];

    Vector3 centre = start.centre, rest = motion;
    const int steps = count > 0 ? stepsFor(motion, start.radius) : 1;
    for (int s = 0; s < steps; s++)
    {
        const Vector3 step = rest / (steps - s);
        centre += step;
        rest -= step;
        pushOutOfPieces(pieces, count, centre, axis, start.radius,
                        [&](const NearPiece &, const PushOut &push) { centre += push.normal * push.depth; });
    }
    moveBy(centre - start.centre, start);
    return centre - start.centre;
}

Vector3 CharacterBody3D::pushAlong(Vector3 path, CollisionObject3D &mover) const
{
    const WorldShape &me = worldShape();
    Vector3 centre = me.centre - path, rest = path;
    const SweptBox box(centre, me.centre, me.halfAxis, me.radius);
    NearPiece pieces[DL_NEAR_PIECES];
    const int count = PhysicsServer3D::piecesOf(mover, box.lo, box.hi, pieces, DL_NEAR_PIECES);
    if (count == 0)
        return {};
    const int steps = stepsFor(path, me.radius);
    for (int s = 0; s < steps; s++)
    {
        const Vector3 step = rest / (steps - s);
        centre += step;
        rest -= step;
        pushOutOfPieces(pieces, count, centre, me.halfAxis, me.radius,
                        [&](const NearPiece &, const PushOut &push) { centre += push.normal * push.depth; });
    }
    return centre - me.centre;
}

bool CharacterBody3D::isInside(CollisionObject3D &mover) const
{
    const WorldShape &me = worldShape();
    const SweptBox box(me.centre, me.centre, me.halfAxis, me.radius);
    NearPiece pieces[DL_NEAR_PIECES];
    const int count = PhysicsServer3D::piecesOf(mover, box.lo, box.hi, pieces, DL_NEAR_PIECES);
    for (int i = 0; i < count; i++)
    {
        PushOut push;
        if (pushOut(mover.worldShape(), mover.shape, pieces[i].triangle, me.centre - me.halfAxis,
                    me.centre + me.halfAxis, me.radius, push) &&
            push.depth > CRUSH_DEPTH)
            return true;
    }
    return false;
}

const KinematicCollision3D &CharacterBody3D::slideCollision(int i) const
{
    DL_ASSERT(i >= 0 && i < slideCount_, "'%s': slideCollision(%d) of %d", name(), i, slideCount_);
    return slides_[i];
}
