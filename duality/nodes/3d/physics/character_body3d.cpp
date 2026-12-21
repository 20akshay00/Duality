#include "duality/core/math/scalar/intrinsics.h"
DL_ARM_FILE // the push-out loop: 64-bit dot products

#include "duality/nodes/3d/physics/character_body3d.h"

#include "duality/core/assert.h"
#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/servers/physics_server3d.h"

#include <algorithm>
#include <initializer_list> // for (v : {&a, &b})

DL_TYPE(CharacterBody3D,
        DL_FIELD(velocity),
        DL_FIELD(upDirection),
        DL_ANGLE(floorMaxAngle),
        DL_FIELD(floorStopOnSlope),
        DL_FIELD(floorSnapLength));

namespace {

// A push counts as a contact only past this depth (fx12 raw, about 0.5 mm): rounding leaves a body
// sliding along a wall a step or so inside it, and that must not read as running into it.
constexpr int32_t TOUCH_DEPTH = 2;
// Times over everything near the body per step; pushes out of one piece rarely put it into another.
constexpr int PASSES = 4;

} // namespace

bool CharacterBody3D::moveAndSlide()
{
    const bool wasOnFloor = onFloor_;
    onFloor_ = onWall_ = onCeiling_ = false;
    floorNormal_ = {};
    slideCount_ = 0;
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
    const Vector3 to = centre + velocity;
    const fx12 grow = radius * 2 + floorSnapLength;
    const Vector3 reach = Vector3{abs(axis.x), abs(axis.y), abs(axis.z)} + Vector3{grow, grow, grow};
    const Vector3 lo = Vector3{std::min(centre.x, to.x), std::min(centre.y, to.y), std::min(centre.z, to.z)} - reach;
    const Vector3 hi = Vector3{std::max(centre.x, to.x), std::max(centre.y, to.y), std::max(centre.z, to.z)} + reach;
    NearPiece pieces[DL_NEAR_PIECES];
    const int count = piecesNear(lo, hi, pieces, DL_NEAR_PIECES);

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
    // TOUCH_DEPTH is a contact, or, for the snap's look below (snapFloor set), only a floor's normal
    // noted there. With floorStopOnSlope a floor lifts the body straight up, rather than pushing it along
    // its normal and so a little down the slope each frame.
    auto pushOutAll = [&](Vector3 &c, Vector3 *snapFloor) {
        // A mesh's triangles share one segment taken into its metres, until the body moves.
        const CollisionObject3D *meshOf = nullptr;
        Vector3 meshAt;
        MeshSegment inMesh{};
        for (int pass = 0; pass < PASSES; pass++)
        {
            bool moved = false;
            for (int i = 0; i < count; i++)
            {
                const CollisionObject3D &o = *pieces[i].object;
                PushOut push;
                bool hit;
                if (o.shape == CollisionShape3D::Mesh)
                {
                    if (&o != meshOf || c != meshAt)
                        inMesh = toMeshSpace(o.worldShape(), c - axis, c + axis, radius), meshOf = &o, meshAt = c;
                    hit = pushOutOfMesh(o.worldShape(), pieces[i].triangle, inMesh, push);
                }
                else
                    hit = pushOut(o.worldShape(), o.shape, pieces[i].triangle, c - axis, c + axis, radius, push);
                if (!hit || push.depth <= 0)
                    continue;
                const fx12 up = hasUp ? push.normal.dot(upDirection) : fx12(0);
                const bool isFloor = hasUp && up >= floorCos;
                c += floorStopOnSlope && isFloor ? upDirection * (push.depth / up) : push.normal * push.depth;
                moved = true;
                if (push.depth.raw() <= TOUCH_DEPTH)
                    continue;
                if (!snapFloor)
                    contact(pieces[i], push);
                else if (isFloor)
                    *snapFloor = push.normal;
            }
            if (!moved)
                break;
        }
    };

    // Steps of at most half the radius, so no step carries the body through a wall.
    const int32_t stepLength = std::max(radius.raw() / 2, int32_t(1));
    const int steps = 1 + (rest.length().raw() - 1) / stepLength;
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
        Vector3 probe = centre - upDirection * floorSnapLength, floorNormal;
        pushOutAll(probe, &floorNormal);
        if (floorNormal != Vector3{} && (probe - centre).dot(upDirection) <= 0)
        {
            centre = probe;
            onFloor_ = true;
            floorNormal_ = floorNormal;
        }
    }
    moveBy(centre - start.centre, start);
    return slideCount_ > 0;
}

const KinematicCollision3D &CharacterBody3D::slideCollision(int i) const
{
    DL_ASSERT(i >= 0 && i < slideCount_, "'%s': slideCollision(%d) of %d", name(), i, slideCount_);
    return slides_[i];
}
