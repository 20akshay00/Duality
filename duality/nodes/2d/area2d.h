// Collision objects: CollisionObject2D (shape, layer, mask) and Area2D (reports
// what enters and leaves it). They are registered with the tree's PhysicsServer
// (nodes/tree/physics_server.h), which runs the overlap pass once per frame and
// answers queries (raycasts, moving shapes). Walkthroughs:
// docs/spawning-signals-collision.html, section 4; docs/physics.html.
//
//   Node2D
//    '- CollisionObject2D   shape, layer, mask; registered with the server
//        |- Area2D          detects: areaEntered / areaExited, bodyEntered / bodyExited
//        '- PhysicsBody2D   blocks and is blocked (physics_body2d.h):
//            |- StaticBody2D       walls, floors, bricks
//            '- CharacterBody2D    moved by code: moveAndCollide / moveAndSlide
//
// Shapes: a circle (radius) or an axis-aligned rectangle (halfSize), centred on
// the node; or a world boundary (Godot's WorldBoundaryShape2D): the infinite line
// through the node, with everything beyond it solid. Its normal is the node's "up"
// (0, -1) turned by its global rotation: a floor as it is, a left wall turned 90
// degrees, a slope in between. Two boundaries never collide, and a body whose shape
// is one can't be moved (it is static by nature). The node's global position and the product of its own and its
// Node2D ancestors' scales apply; rotation is ignored (TODO: rotated shapes).
//
// Who is told: A gets areaEntered(B) when A.mask & B.layer is non-zero, as in
// Godot. Each side decides for itself.

#pragma once

#include "duality/nodes/2d/node2d.h"
#include "duality/nodes/object/signal.h"

#include <cstdint>

enum class CollisionShape : uint8_t
{
    Circle,
    Rect,
    WorldBoundary, // an infinite line through the node, solid beyond it (see below)
};

DL_ENUM(CollisionShape,
        DL_ENUM_VALUE(CollisionShape, Circle),
        DL_ENUM_VALUE(CollisionShape, Rect),
        DL_ENUM_VALUE(CollisionShape, WorldBoundary))

class PhysicsServer;
class PhysicsBody2D;

class CollisionObject2D : public Node2D
{
    DL_NODE(CollisionObject2D, Node2D)

public:
    ~CollisionObject2D() override; // destroyed while registered: unregisters, telling no one

    CollisionShape shape = CollisionShape::Circle;
    fx12 radius = 8;     // circle
    Vector2 halfSize{8, 8}; // rectangle: half its width and height
    int layer = 1;       // the layers this object is on (bits)
    int mask = 0;        // the layers it detects (bits)

    // Do the shapes overlap? Uses the global transforms as of the last propagate()
    // (so for nodes in a tree; a node outside one has no global transform).
    bool overlaps(const CollisionObject2D &other) const;

    // The shape in world space, as of the last overlap pass or the object's own last
    // move (moveAndCollide), whichever came later.
    struct WorldShape
    {
        Vector2 centre;
        fx12 radius;
        Vector2 half;
        Vector2 normal; // a world boundary's
    };
    const WorldShape &worldShape() const { return world_; }
    const CollisionObject2D *nextInWorld() const { return next_; }

protected:
    void engineEnterTree() override;
    void engineExitTree() override;

    bool detects_ = false; // only detectors (Area2D) are told about overlaps

private:
    friend class PhysicsServer;
    friend class PhysicsBody2D;
    WorldShape computeWorldShape() const; // where it is now (parentTransform() * position)
    static bool test(const WorldShape &a, CollisionShape shapeA, const WorldShape &b, CollisionShape shapeB);

public:
    // How far a shape reaches along the unit vector n from its centre.
    static fx12 extentAlong(const WorldShape &w, CollisionShape kind, Vector2 n);

private:

    PhysicsServer *registeredIn_ = nullptr;
    CollisionObject2D *prev_ = nullptr, *next_ = nullptr; // the world's list, in registration order
    uint32_t serial_ = 0;                                  // registration order
    WorldShape world_{};
};

class Area2D : public CollisionObject2D
{
    DL_NODE(Area2D, CollisionObject2D)

public:
    Area2D() { detects_ = true; }

    Signal<Area2D &> areaEntered, areaExited;
    Signal<PhysicsBody2D &> bodyEntered, bodyExited; // bodies on a layer in its mask
};
