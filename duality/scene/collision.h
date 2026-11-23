// Collision detection: CollisionObject2D (shape, layer, mask), Area2D (reports
// what enters and leaves it), and the overlap pass (CollisionWorld) that the
// scene tree runs once per frame. Walkthrough: docs/spawning-signals-collision.html, section 4.
//
//   Node2D
//    '- CollisionObject2D   shape, layer, mask; registered with the overlap pass
//        '- Area2D          detects: areaEntered / areaExited signals
//       (later: PhysicsBody2D -> StaticBody2D, CharacterBody2D, as in Godot)
//
// Shapes: a circle (radius) or an axis-aligned rectangle (halfSize), centred on
// the node. The node's global position and the product of its own and its
// Node2D ancestors' scales apply; rotation is ignored (TODO: rotated shapes).
//
// Who is told: A gets areaEntered(B) when A.mask & B.layer is non-zero, as in
// Godot. Each side decides for itself.
//
// The pass (CollisionWorld::update, after propagate()) tests every detecting
// object against every other, keeps the overlapping pairs, and emits the
// difference to last frame: pairs that ended (areaExited), then pairs that
// began (areaEntered). When an object leaves the tree, the objects that
// detected it get areaExited at once. Order is deterministic (by when objects
// entered the tree), so it is the same on the DS and the PC.

#pragma once

#include "duality/scene/node2d.h"
#include "duality/scene/signal.h"

#include <cstdint>

enum class CollisionShape : uint8_t
{
    Circle,
    Rect,
};

DL_ENUM(CollisionShape,
        DL_ENUM_VALUE(CollisionShape, Circle),
        DL_ENUM_VALUE(CollisionShape, Rect))

// How many overlapping pairs the pass can track.
#ifndef DL_OVERLAPS
#define DL_OVERLAPS 128
#endif

class CollisionWorld;

class CollisionObject2D : public Node2D
{
    DL_NODE(CollisionObject2D, Node2D)

public:
    ~CollisionObject2D() override; // destroyed while registered: unregisters, telling no one

    CollisionShape shape = CollisionShape::Circle;
    fx12 radius = 8;     // circle
    Vec2 halfSize{8, 8}; // rectangle: half its width and height
    int layer = 1;       // the layers this object is on (bits)
    int mask = 0;        // the layers it detects (bits)

    // Do the shapes overlap? Uses the global transforms as of the last propagate()
    // (so for nodes in a tree; a node outside one has no global transform).
    bool overlaps(const CollisionObject2D &other) const;

    // The shape in world space, as of the last overlap pass (for drawing it).
    struct WorldShape
    {
        Vec2 centre;
        fx12 radius;
        Vec2 half;
    };
    const WorldShape &worldShape() const { return world_; }
    const CollisionObject2D *nextInWorld() const { return next_; }

protected:
    void engineEnterTree() override;
    void engineExitTree() override;

    bool detects_ = false; // only detectors (Area2D) are told about overlaps

private:
    friend class CollisionWorld;
    WorldShape computeWorldShape() const;
    static bool test(const WorldShape &a, CollisionShape shapeA, const WorldShape &b, CollisionShape shapeB);

    CollisionWorld *registeredIn_ = nullptr;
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
};

class CollisionWorld
{
public:
    void add(CollisionObject2D &object);
    // Tells the objects that detected it (unless `notify` is false: used when the
    // object is being destroyed and can't be passed to handlers any more).
    void remove(CollisionObject2D &object, bool notify = true);
    void update();                          // the per-frame pass

    const CollisionObject2D *first() const { return first_; }
    int overlapCount() const { return count_; }
    bool isOverlapping(const CollisionObject2D &object) const; // in any current pair, either side

private:
    struct Pair
    {
        CollisionObject2D *a; // the detector
        CollisionObject2D *b; // what it detects
    };
    static bool before(const Pair &x, const Pair &y); // order by registration
    int find(const Pair &p) const;                    // index in pairs_, or -1
    void insert(const Pair &p);
    void erase(int index);
    static void emit(const Pair &p, bool entered);

    CollisionObject2D *first_ = nullptr, *last_ = nullptr;
    uint32_t nextSerial_ = 0;
    Pair pairs_[DL_OVERLAPS]; // current overlaps, sorted by (a, b) registration order
    int count_ = 0;
    Pair scratch_[DL_OVERLAPS], began_[DL_OVERLAPS], ended_[DL_OVERLAPS]; // used inside update()
};
