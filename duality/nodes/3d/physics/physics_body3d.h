// PhysicsBody3D: the base of 3D bodies, as PhysicsBody2D is in 2D. No simulation: bodies don't fall,
// bounce or push by themselves; a body blocks others and is blocked, and code moves it.
//
//   PhysicsBody3D      moveAndCollide(motion): move until touching a body, report it
//    |- StaticBody3D       floors, walls: never moves by itself (static_body3d.h)
//    '- CharacterBody3D    moveAndSlide: slides along what it touches (character_body3d.h)
//
// Units: metres per call (the engine steps once per frame). Only spheres and capsules move.
// moveAndCollide moves the node at once (position changes, and the server sees it there), but
// globalTransform() is updated by the next propagate(), like any position change. The distance
// travelled to a contact is rounded towards zero: a body ends at the contact or just short of it.

#pragma once

#include "duality/nodes/3d/physics/collision_object3d.h"

/// What a 3D move ran into: false (empty) if it ran into nothing.
struct KinematicCollision3D
{
    /// What it hit. Valid until the end of the frame.
    CollisionObject3D *collider = nullptr;
    /// The contact point, in world metres (approximate: on the mover's surface, along the normal).
    Vector3 position;
    /// The collider's outward surface direction at the contact (length 1), pointing back at the mover.
    Vector3 normal;
    /// The part of the motion done, in metres.
    Vector3 travel;
    /// The part of the motion not done, in metres.
    Vector3 remainder;
    /// True if the move hit something.
    explicit operator bool() const { return collider != nullptr; }
};

/// The base of 3D bodies: they block each other, and code moves them. Nothing falls or bounces by itself.
///
/// There is no physics simulation: no gravity, mass, friction or pushing. A body moves only when its code
/// moves it, and stops at what it runs into. Use a `StaticBody3D` for what stays put; an `Area3D` detects
/// without blocking.
///
/// `moveAndCollide()` moves the body by a motion in metres until it touches a body on its `mask`, and
/// returns a `KinematicCollision3D` describing the contact (empty if it hit nothing):
///
///     if (KinematicCollision3D c = moveAndCollide(velocity))
///         velocity = velocity.bounce(c.normal);
///
/// Only spheres and capsules can move. Bodies start on layer 1 with `mask` 1. One move must be under
/// 64 m; the whole path is tested, so a fast body can't pass through a thin wall between frames, and it
/// ends at the contact or just short of it. A moving body stops at another instead of shoving it, except that
/// a `StaticBody3D` that moves carries and pushes `CharacterBody3D`s.
class PhysicsBody3D : public CollisionObject3D
{
    DL_NODE(PhysicsBody3D, CollisionObject3D)

public:
    PhysicsBody3D() { mask = 1; }

    /// Moves the body by `motion` (world metres, under 64) until it touches a body on its `mask`, and
    /// returns what it touched (false if nothing).
    ///
    /// Only a Sphere or a Capsule can move. It stops at the contact or just short of it. With `testOnly`
    /// it reports what it would touch but doesn't move. `position` changes at once; globalPosition()
    /// catches up at the next transform update.
    KinematicCollision3D moveAndCollide(Vector3 motion, bool testOnly = false);

protected:
    // For CharacterBody3D's push-out. The shape where the body is now.
    WorldShape currentShape() const { return computeWorldShape(); }
    // The bodies and mesh triangles on `mask` near the world box lo..hi (PhysicsServer3D::piecesNear).
    int piecesNear(Vector3 lo, Vector3 hi, NearPiece *out, int capacity) const;
    // Moves the body by `travel` world metres at once: its position, and where the server sees it, which
    // is `from` (its shape at the start of the move) moved along, not computed again.
    void moveBy(Vector3 travel, const WorldShape &from);

private:
    void movePositionBy(Vector3 travel); // the same, but the server still sees it where it was
};
