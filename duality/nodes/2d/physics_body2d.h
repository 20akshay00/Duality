// Physics bodies, as in Godot (walkthrough: docs/physics.html). No simulation:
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

#include "duality/nodes/2d/collision_object2d.h"
#include "duality/nodes/2d/tile_map_layer.h"

// What a move ran into (Godot's KinematicCollision2D). Empty (false) if nothing.
struct KinematicCollision2D
{
    Node2D *collider = nullptr; // a CollisionObject2D or a TileMapLayer; valid until the end of the frame
    MapCell mapCell;            // the tile's cell, when the collider is a TileMapLayer
    Vector2 position;  // the contact point (approximately, for two rectangles: on the edge)
    Vector2 normal;    // the collider's outward unit normal there: points back at the mover
    Vector2 travel;    // the part of the motion done
    Vector2 remainder; // the part not done
    explicit operator bool() const { return collider != nullptr; }
};

/// The base of bodies: they block each other, and code moves them. Nothing falls or bounces by itself.
class PhysicsBody2D : public CollisionObject2D
{
    DL_NODE(PhysicsBody2D, CollisionObject2D)

public:
    PhysicsBody2D() { mask = 1; }

    // Move by `motion` (world pixels, under 512 px) until touching a body on `mask`.
    // testOnly: report, but don't move.
    KinematicCollision2D moveAndCollide(Vector2 motion, bool testOnly = false);
};
