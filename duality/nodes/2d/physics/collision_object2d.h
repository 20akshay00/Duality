// CollisionObject2D: the base of everything that collides (its shape, layer and
// mask); Area2D (area2d.h) detects, PhysicsBody2D (physics_body2d.h) blocks. They
// are registered with the tree's PhysicsServer
// (nodes/servers/physics_server.h), which runs the overlap pass once per frame and
// answers queries (raycasts, moving shapes). Walkthroughs:
// docs/learning/spawning-signals-collision.html, section 4; docs/learning/physics.html.
//
//   Node2D
//    '- CollisionObject2D   shape, layer, mask; registered with the server
//        |- Area2D          detects: areaEntered / areaExited, bodyEntered / bodyExited
//        '- PhysicsBody2D   blocks and is blocked (physics_body2d.h):
//            |- StaticBody2D       walls, floors, bricks
//            '- CharacterBody2D    moved by code: moveAndCollide / moveAndSlide
//
// Shapes, centred on the node (its global position, rotation and scale apply):
//   Circle         radius (scaled by the larger scale)
//   Rect           halfSize; turned with the node (a rotated one is a polygon inside)
//   Capsule        radius and height (Godot's CapsuleShape2D: upright, `height` from
//                  end to end), turned with the node
//   Polygon        a convex polygon of up to 8 points (setPolygon in code;
//                  "polygon": [[x, y], ...] in scene files); a slope, a ramp
//   WorldBoundary  Godot's WorldBoundaryShape2D: the infinite line through the node,
//                  everything beyond it solid. Its normal is the node's "up" (0, -1)
//                  turned by its global rotation: a floor as it is, a left wall
//                  turned 90 degrees, a slope in between. Two boundaries never
//                  collide, and a body whose shape is one can't be moved.
// All but the boundary are convex polygons grown by a radius inside (core/math/geometry/point_cast.h).
//
// One-way (Godot's one_way_collision): `oneWay` blocks only motions that arrive
// against the side facing the node's "up" from outside: a platform to jump through
// from below and land on. A body that starts more than ONE_WAY_MARGIN inside passes.
//
// Who is told: A gets areaEntered(B) when A.mask & B.layer is non-zero, as in
// Godot. Each side decides for itself.

#pragma once

#include "duality/core/math/geometry/point_cast.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/object/signal.h"

#include <cstdint>

/// The shape of a collision object, centred on the node; it turns and scales with it.
enum class CollisionShape : uint8_t
{
    /// A circle of `radius`.
    Circle,
    /// A rectangle `halfSize` from the centre each way.
    Rect,
    /// An infinite line through the node, everything beyond it solid: a floor as it is, a wall when
    /// turned.
    WorldBoundary, // an infinite line through the node, solid beyond it (see below)
    /// An upright capsule: `radius` wide, `height` from end to end.
    Capsule,
    /// A convex polygon of up to 8 points (`polygon`).
    Polygon,
};

DL_ENUM(CollisionShape,
        DL_ENUM_VALUE(CollisionShape, Circle),
        DL_ENUM_VALUE(CollisionShape, Rect),
        DL_ENUM_VALUE(CollisionShape, WorldBoundary),
        DL_ENUM_VALUE(CollisionShape, Capsule),
        DL_ENUM_VALUE(CollisionShape, Polygon))

class PhysicsServer;
class PhysicsBody2D;

/// The base of everything that collides: a shape, the layers it is on and the layers it detects.
///
/// A game places one of its kinds: an `Area2D` detects what overlaps it and blocks nothing, a
/// `PhysicsBody2D` (`StaticBody2D`, `CharacterBody2D`) blocks and is blocked. Both take their shape and
/// layers from here.
///
/// The shape is centred on the node and turns and scales with it: a circle of `radius`, a rectangle of
/// `halfSize`, a capsule of `radius` and `height`, a convex polygon of up to 8 points (`polygonPoints`,
/// or `setPolygon()` in code), or a world boundary, an endless line with everything beyond it solid.
/// `oneWay` makes a platform that can be jumped through from below and landed on.
///
/// Layers are bits, named in the project's settings: `layer` says which layers the object is on, `mask`
/// which layers it detects or is blocked by. A detects B when A's `mask` shares a bit with B's `layer`;
/// each side decides for itself, so a coin can detect the player without the player detecting the coin.
/// `mask` starts at 0 here (an area detects nothing until it is set), and at 1 on bodies. `overlaps()`
/// asks directly whether two objects touch now, whatever their layers.
///
/// Every frame each area is tested against every other collision object, and each query looks at every
/// object: fine for the tens of objects a DS scene has. At most 128 pairs can overlap at once (raise it
/// in Project Settings > Engine limits > Overlapping pairs); radii must stay under 256 pixels.
class CollisionObject2D : public Node2D
{
    DL_NODE(CollisionObject2D, Node2D)

public:
    ~CollisionObject2D() override; // destroyed while registered: unregisters, telling no one

    static constexpr fx12 ONE_WAY_MARGIN = 1; // px: deeper inside a one-way shape, a body passes

    /// The shape's kind: Circle, Rect, Capsule, Polygon or WorldBoundary.
    /// @group Shape
    CollisionShape shape = CollisionShape::Circle;
    /// A circle's or capsule's radius, in pixels.
    /// @range 0 128 0.5
    /// @group Shape
    /// @showIf shape Circle Capsule
    fx12 radius = 8;     // circle, capsule
    /// A rectangle's half width and half height, in pixels.
    /// @group Shape
    /// @showIf shape Rect
    Vector2 halfSize{8, 8}; // rectangle: half its width and height
    /// A capsule's height from end to end, in pixels.
    /// @range 0 256 0.5
    /// @group Shape
    /// @showIf shape Capsule
    fx12 height = 32;    // capsule: from end to end
    /// The physics layers this object is on (bits; named in the project's settings).
    /// @flags layers
    /// @group Collision
    int layer = 1;       // the layers this object is on (bits)
    /// The physics layers it detects or is blocked by (bits).
    /// @flags layers
    /// @group Collision
    int mask = 0;        // the layers it detects (bits)
    /// Blocks only what arrives against the side its "up" faces: a platform to jump through from below
    /// and land on.
    ///
    /// A body that starts more than 1 pixel inside it passes through.
    /// @group Collision
    bool oneWay = false; // blocks only from the side its "up" faces

    /// Sets a Polygon shape's points, in the node's space, in pixels: convex, in either order, at most 8.
    ///
    /// Stops with an error if they aren't convex or there are more than 8. 0 points: no polygon.
    // In scene files: "polygon": [[x, y], ...] (the PointList accessors).
    void setPolygon(const Vector2 *points, int count);
    int polygonCount() const { return polygonCount_; }
    const Vector2 *polygon() const { return polygon_; }
    /// A Polygon's points, in the node's space: convex, in either order, at most 8.
    /// @group Shape
    /// @showIf shape Polygon
    PointList polygonPoints() const { return {polygon_, polygonCount_}; }
    void setPolygonPoints(PointList points) { setPolygon(points.points, points.count); }

    /// Whether this object's shape and `other`'s overlap now, whatever their layers and masks.
    ///
    /// Both must be in the tree.
    // Uses the parents' global transforms as of the last propagate().
    bool overlaps(const CollisionObject2D &other) const;

    // The shape in world space, as of the last overlap pass or the object's own last
    // move (moveAndCollide, but not a StaticBody2D's), whichever came later.
    struct WorldShape
    {
        Vector2 centre;
        fx12 radius;
        Vector2 half;
        Vector2 up;     // the node's "up" in the world: a world boundary's normal, a one-way shape's open side
        Vector2 points[MAX_POLYGON_POINTS]; // a polygon outline (Polygon, Capsule, a rotated Rect), positive sense
        uint8_t pointCount = 0;             // 0: Circle / unrotated Rect (centre, radius, half)
        bool oneWay = false;
    };
    const WorldShape &worldShape() const { return world_; }
    // A shape as its node states it, before the node's place, turn and scale.
    struct ShapeSettings
    {
        CollisionShape kind = CollisionShape::Circle;
        fx12 radius;
        Vector2 halfSize;
        fx12 height;
        const Vector2 *polygon = nullptr; // convex, in the positive sense (setPolygon, orientPolygon)
        int polygonCount = 0;
        bool oneWay = false;
    };
    // That shape in the world, on `node` as it is placed now (ShapeCast2D has one without colliding).
    static WorldShape worldShapeOf(const Node2D &node, const ShapeSettings &settings);
    // Checks `node`'s polygon (setPolygon's rules; panics) and writes it to `out` in the positive sense.
    // Returns the count.
    static int storePolygon(const Node2D &node, const Vector2 *points, int count, Vector2 (&out)[MAX_POLYGON_POINTS]);
    const CollisionObject2D *nextInWorld() const { return next_; }

protected:
    void engineEnterTree() override;
    void engineExitTree() override;

    bool detects_ = false; // only detectors (Area2D) are told about overlaps
    bool rides_ = false;   // a CharacterBody2D: moving bodies carry and push it (a flag, as a destructor has lost the type)

private:
    friend class PhysicsServer;
    friend class PhysicsBody2D;
    WorldShape computeWorldShape() const; // where it is now (parentTransform() * position)
    static bool test(const WorldShape &a, CollisionShape shapeA, const WorldShape &b, CollisionShape shapeB);

public:
    // How far a shape reaches along the unit vector n from its centre.
    static fx12 extentAlong(const WorldShape &w, CollisionShape kind, Vector2 n);
    // Its half size around its centre (an axis-aligned bound).
    static Vector2 boundsHalf(const WorldShape &w, CollisionShape kind);
    // The shape as a convex polygon grown by a radius (point_cast.h): its points in the
    // world (a circle: its centre; a rectangle: its corners). Returns the count.
    static int outline(const WorldShape &w, CollisionShape kind, Vector2 *points, fx12 &radius);

private:

    Vector2 polygon_[MAX_POLYGON_POINTS];
    uint8_t polygonCount_ = 0;
    PhysicsServer *registeredIn_ = nullptr;
    // Two singly linked lists of the world's objects (one pointer each: scene memory is tight).
    CollisionObject2D *next_ = nullptr;  // in registration order
    CollisionObject2D *xNext_ = nullptr; // by the bounding box's left edge (the overlap pass's sweep)
    uint32_t serial_ = 0;                // registration order
    WorldShape world_{};
    Vector2 worldHalf_; // boundsHalf(world_), for the overlap pass's box test
};
