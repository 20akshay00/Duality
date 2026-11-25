// CollisionWorld: the overlap pass over the tree's CollisionObject2Ds (nodes/2d/area2d.h),
// run once per frame by the SceneTree after propagate(). Walkthrough:
// docs/spawning-signals-collision.html, section 4.
//
// It tests every detecting object against every other, keeps the overlapping
// pairs, and emits the difference to last frame: pairs that ended (areaExited),
// then pairs that began (areaEntered). When an object leaves the tree, the
// objects that detected it get areaExited at once. Order is deterministic (by
// when objects entered the tree), so it is the same on the DS and the PC.

#pragma once

#include "duality/nodes/2d/area2d.h"

#include <cstdint>

// How many overlapping pairs the pass can track.
#ifndef DL_OVERLAPS
#define DL_OVERLAPS 128
#endif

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
