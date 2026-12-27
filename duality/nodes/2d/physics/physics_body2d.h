// Physics bodies, as in Godot (walkthrough: docs/learning/physics.html). No simulation:
// bodies don't fall, bounce or push by themselves. A body blocks others and is
// blocked; code moves it.
//
//   PhysicsBody2D      moveAndCollide(motion): move until touching a body, report it
//    |- StaticBody2D       walls, floors, bricks: never moves by itself (static_body2d.h)
//    '- CharacterBody2D    velocity + moveAndSlide(): slide along what it touches;
//                          isOnFloor() / isOnWall() / isOnCeiling(); stays put
//                          on slopes and follows them down (character_body2d.h)
//
// A bouncing ball is a CharacterBody2D (or any body) whose code reflects its
// velocity on a collision:
//
//     if (KinematicCollision2D c = moveAndCollide(velocity))
//         velocity = velocity.bounce(c.normal);
//
// Units: pixels, and velocity in pixels per frame (the engine steps once per
// frame). A body moves against the bodies on its `mask` (default: layer 1, as in
// Godot). Moving bodies count as fixed while another one moves.
//
// moveAndCollide moves the node at once (position changes, and the server sees it
// there), but globalTransform() is updated by the next propagate(), like any
// position change (decision D3). The distance travelled to a contact is rounded
// towards zero: a body ends at the contact or just short of it, never inside.
//
// Tiles (13d): a TileMapLayer's tiles block bodies too; the collider is then the
// layer, and `mapCell` the tile's cell.

#pragma once

#include "duality/nodes/2d/canvas/tile_map_layer.h"
#include "duality/nodes/2d/physics/collision_object2d.h"

/// What a move ran into: false (empty) if it ran into nothing.
struct KinematicCollision2D
{
    /// What it hit: a CollisionObject2D or a TileMapLayer. Valid until the end of the frame.
    Node2D *collider = nullptr;
    /// The tile's cell, when the collider is a TileMapLayer.
    MapCell mapCell;
    /// The contact point, in world pixels (approximate: between two rectangles, somewhere on the edge).
    Vector2 position;
    /// The collider's outward surface direction at the contact (length 1), pointing back at the mover.
    Vector2 normal;
    /// The part of the motion done, in pixels.
    Vector2 travel;
    /// The part of the motion not done, in pixels.
    Vector2 remainder;
    /// True if the move hit something.
    explicit operator bool() const { return collider != nullptr; }
};

/// The base of bodies: they block each other, and code moves them. Nothing falls or bounces by itself.
///
/// There is no physics simulation: no gravity, mass, friction or pushing. A body moves only when its code
/// moves it, and stops at what it runs into. Use a `StaticBody2D` for what stays put (walls, floors,
/// bricks) and a `CharacterBody2D` for what code steers (a player, an enemy, a ball); an `Area2D` detects
/// without blocking.
///
/// `moveAndCollide()` moves the body by a motion in pixels until it touches a body or tile on its `mask`,
/// and returns a `KinematicCollision2D` describing the contact (empty if it hit nothing). A bouncing ball
/// reflects its velocity off the surface it hit:
///
///     if (KinematicCollision2D c = moveAndCollide(velocity))
///         velocity = velocity.bounce(c.normal);
///
/// Bodies start on layer 1 with `mask` 1, so they block each other until the layers say otherwise; the
/// tiles of a `TileMapLayer` block them too. Units are pixels, and speeds pixels per frame (about 60
/// frames a second). One move must be under 512 pixels; the whole path is tested, so a fast body can't
/// pass through a thin wall between frames, and it ends at the contact or just short of it, never inside.
/// A moving body stops at another instead of shoving it, except that a `StaticBody2D` that moves carries
/// and pushes `CharacterBody2D`s, and that a `CharacterBody2D` with a `pushStrength` pushes those with a `weight`.
class PhysicsBody2D : public CollisionObject2D
{
    DL_NODE(PhysicsBody2D, CollisionObject2D)

public:
    PhysicsBody2D() { mask = 1; }

    /// Moves the body by `motion` (world pixels, under 512 a side) until it touches a body or tile on its
    /// `mask`, and returns what it touched (false if nothing).
    ///
    /// It stops at the contact or just short of it, never inside. With `testOnly` it reports what it
    /// would touch but doesn't move. `position` changes at once; globalPosition() catches up at the next
    /// transform update, as after any change of position.
    KinematicCollision2D moveAndCollide(Vector2 motion, bool testOnly = false);

protected:
    friend class PhysicsServer;
    WorldShape currentShape() const { return computeWorldShape(); } // where the body is now
    void moveBy(Vector2 travel); // world pixels, tested against nothing
};
