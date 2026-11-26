// PhysicsServer: every CollisionObject2D in the tree (nodes/2d/area2d.h), and what
// can be asked of them (Godot's PhysicsServer2D and its space queries, without
// RIDs: one thread, one backend, nodes in pools). Walkthroughs:
// docs/spawning-signals-collision.html, section 4; docs/physics.html.
//
// The overlap pass, once per frame after propagate(): every detecting object
// (Area2D) against every other; it keeps the overlapping pairs and emits the
// difference to last frame: pairs that ended (areaExited / bodyExited), then pairs
// that began (areaEntered / bodyEntered). When an object leaves the tree, the
// objects that detected it are told at once. Order is deterministic (by when
// objects entered the tree), so it is the same on the DS and the PC.
//
// Queries, at any time (process() included): raycast, and castShape (a shape
// moving in a straight line: what CharacterBody2D::moveAndCollide uses). They see
// every object where the last overlap pass left it, except bodies moved by
// moveAndCollide since, which are seen where they are now. Only PhysicsBody2Ds
// block a moving shape; a ray hits bodies, and areas if asked. Rotation is
// ignored, as in the overlap pass.

#pragma once

#include "duality/nodes/2d/area2d.h"

#include <cstdint>

// How many overlapping pairs the pass can track.
#ifndef DL_OVERLAPS
#define DL_OVERLAPS 128
#endif

// What a query hit. `collider` is valid until the end of the frame (a freed node
// is destroyed at the frame's end, not before).
struct PhysicsHit
{
    CollisionObject2D *collider = nullptr;
    fx12 t;      // the fraction of the ray or motion before contact (0..1)
    Vector2 point;  // ray: where it touched; castShape: the moving shape's centre then
    Vector2 normal; // the surface's outward unit normal there
    explicit operator bool() const { return collider != nullptr; }
};

struct RayQuery
{
    Vector2 from, to;
    int mask = 1;                                 // layers it hits
    bool bodies = true, areas = false;            // what kinds it hits
    bool hitFromInside = false;                   // starting inside: hit at t = 0 (unless heading out)
    const CollisionObject2D *exclude = nullptr;   // e.g. the caster itself
};

class PhysicsServer
{
public:
    // The nearest hit along the ray (the earliest registered on a tie).
    PhysicsHit raycast(const RayQuery &query) const;
    // `shape` moving by `motion` (world pixels, under 512 px a step), against the
    // bodies on `mask`: the first contact. Touching or overlapping a body only stops
    // a motion that goes further into it, so a body can slide along or leave one.
    PhysicsHit castShape(const CollisionObject2D::WorldShape &shape, CollisionShape kind, Vector2 motion, int mask,
                         const CollisionObject2D *exclude) const;

    void add(CollisionObject2D &object);
    // Tells the objects that detected it (unless `notify` is false: used when the
    // object is being destroyed and can't be passed to handlers any more).
    void remove(CollisionObject2D &object, bool notify = true);
    void update();                          // the per-frame pass

    // Counts overlap passes (frames): a RayCast2D keeps its answer for one.
    uint32_t step() const { return step_; }

    const CollisionObject2D *first() const { return first_; }
    int overlapCount() const { return count_; }
    bool isOverlapping(const CollisionObject2D &object) const; // in any current pair, either side

private:
    struct OverlapPair
    {
        CollisionObject2D *detector; // the area that reports the overlap
        CollisionObject2D *detected; // what it overlaps
    };
    static bool before(const OverlapPair &x, const OverlapPair &y); // order by registration
    int find(const OverlapPair &p) const;                    // index in pairs_, or -1
    void insert(const OverlapPair &p);
    void erase(int index);
    static void emit(const OverlapPair &p, bool entered);

    CollisionObject2D *first_ = nullptr, *last_ = nullptr;
    uint32_t nextSerial_ = 0;
    OverlapPair pairs_[DL_OVERLAPS]; // current overlaps, sorted by (a, b) registration order
    int count_ = 0;
    uint32_t step_ = 0;
    OverlapPair scratch_[DL_OVERLAPS], began_[DL_OVERLAPS], ended_[DL_OVERLAPS]; // used inside update()
};
