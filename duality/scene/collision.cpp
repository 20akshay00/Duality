#include "duality/scene/collision.h"

#include "duality/core/assert.h"
#include "duality/scene/scene_tree.h"

#include <cstdint>

DL_TYPE(CollisionObject2D,
        DL_FIELD(shape),
        DL_FIELD(radius),
        DL_FIELD(halfSize),
        DL_FIELD(layer),
        DL_FIELD(mask));

DL_TYPE(Area2D, DL_SIGNAL(areaEntered), DL_SIGNAL(areaExited));

// --- Shapes -----------------------------------------------------------------------------

namespace {

fx12 abs(fx12 v) { return v < 0 ? -v : v; }
fx12 max(fx12 a, fx12 b) { return a < b ? b : a; }

// Squares and sums of squares in 64 bits: a distance of 300 px is 300 * 4096 in
// fx12, and its square (24 fraction bits) needs about 41 bits.
int64_t square(int64_t v) { return v * v; }

int64_t clampRaw(int64_t v, int64_t lo, int64_t hi) { return v < lo ? lo : v > hi ? hi : v; }

} // namespace

CollisionObject2D::WorldShape CollisionObject2D::computeWorldShape() const
{
    // Scale: this node's and its Node2D ancestors' (rotation is ignored).
    Vec2 s = scale;
    for (const Node *n = parent(); n; n = n->parent())
        if (const Node2D *n2 = n->as<Node2D>())
            s = {s.x * n2->scale.x, s.y * n2->scale.y};
    s = {abs(s.x), abs(s.y)};

    WorldShape w;
    w.centre = globalPosition();
    w.radius = radius * max(s.x, s.y);
    w.half = {halfSize.x * s.x, halfSize.y * s.y};
    return w;
}

// Touching edges don't count as overlapping (strict comparisons).
bool CollisionObject2D::test(const WorldShape &a, CollisionShape shapeA, const WorldShape &b, CollisionShape shapeB)
{
    int64_t dx = int64_t(a.centre.x.raw()) - b.centre.x.raw();
    int64_t dy = int64_t(a.centre.y.raw()) - b.centre.y.raw();

    if (shapeA == CollisionShape::Circle && shapeB == CollisionShape::Circle)
        return square(dx) + square(dy) < square(int64_t(a.radius.raw()) + b.radius.raw());

    if (shapeA == CollisionShape::Rect && shapeB == CollisionShape::Rect)
        return (dx < 0 ? -dx : dx) < int64_t(a.half.x.raw()) + b.half.x.raw() &&
               (dy < 0 ? -dy : dy) < int64_t(a.half.y.raw()) + b.half.y.raw();

    // Circle and rectangle: the rectangle's point nearest the circle's centre.
    const WorldShape &c = shapeA == CollisionShape::Circle ? a : b;
    const WorldShape &r = shapeA == CollisionShape::Circle ? b : a;
    int64_t cx = c.centre.x.raw(), cy = c.centre.y.raw();
    int64_t px = clampRaw(cx, int64_t(r.centre.x.raw()) - r.half.x.raw(), int64_t(r.centre.x.raw()) + r.half.x.raw());
    int64_t py = clampRaw(cy, int64_t(r.centre.y.raw()) - r.half.y.raw(), int64_t(r.centre.y.raw()) + r.half.y.raw());
    return square(cx - px) + square(cy - py) < square(c.radius.raw());
}

bool CollisionObject2D::overlaps(const CollisionObject2D &other) const
{
    return test(computeWorldShape(), shape, other.computeWorldShape(), other.shape);
}

CollisionObject2D::~CollisionObject2D()
{
    if (registeredIn_)
        registeredIn_->remove(*this, false);
}

void CollisionObject2D::engineEnterTree()
{
    Node2D::engineEnterTree();
    tree()->collisions().add(*this);
}

void CollisionObject2D::engineExitTree()
{
    if (registeredIn_)
        registeredIn_->remove(*this);
    Node2D::engineExitTree();
}

// --- The overlap pass ------------------------------------------------------------------

void CollisionWorld::add(CollisionObject2D &o)
{
    DL_ASSERT(!o.registeredIn_, "CollisionWorld: '%s' is already registered", o.name());
    o.registeredIn_ = this;
    o.serial_ = nextSerial_++;
    o.prev_ = last_;
    o.next_ = nullptr;
    (last_ ? last_->next_ : first_) = &o;
    last_ = &o;
    o.world_ = o.computeWorldShape();
}

void CollisionWorld::remove(CollisionObject2D &o, bool notify)
{
    // Its pairs end now; whoever detected it is told (it is leaving, so it isn't).
    // A handler may remove other objects meanwhile, so search again after each.
    for (int i = 0; i < count_;)
    {
        Pair p = pairs_[i];
        if (p.a != &o && p.b != &o)
        {
            i++;
            continue;
        }
        erase(i);
        if (notify && p.b == &o && p.a->registeredIn_)
            emit(p, false);
        i = 0;
    }
    (o.prev_ ? o.prev_->next_ : first_) = o.next_;
    (o.next_ ? o.next_->prev_ : last_) = o.prev_;
    o.prev_ = o.next_ = nullptr;
    o.registeredIn_ = nullptr;
}

bool CollisionWorld::before(const Pair &x, const Pair &y)
{
    return x.a->serial_ != y.a->serial_ ? x.a->serial_ < y.a->serial_ : x.b->serial_ < y.b->serial_;
}

int CollisionWorld::find(const Pair &p) const
{
    for (int i = 0; i < count_; i++)
        if (pairs_[i].a == p.a && pairs_[i].b == p.b)
            return i;
    return -1;
}

void CollisionWorld::insert(const Pair &p)
{
    DL_ASSERT(count_ < DL_OVERLAPS, "collision: more than %d overlapping pairs (raise DL_OVERLAPS)", DL_OVERLAPS);
    int i = count_;
    while (i > 0 && before(p, pairs_[i - 1]))
    {
        pairs_[i] = pairs_[i - 1];
        i--;
    }
    pairs_[i] = p;
    count_++;
}

void CollisionWorld::erase(int index)
{
    for (int i = index; i + 1 < count_; i++)
        pairs_[i] = pairs_[i + 1];
    count_--;
}

void CollisionWorld::emit(const Pair &p, bool entered)
{
    // Only areas are told, and (until physics bodies exist) only about areas.
    Area2D *a = p.a->as<Area2D>();
    Area2D *b = p.b->as<Area2D>();
    if (!a || !b)
        return;
    (entered ? a->areaEntered : a->areaExited).emit(*b);
}

bool CollisionWorld::isOverlapping(const CollisionObject2D &o) const
{
    for (int i = 0; i < count_; i++)
        if (pairs_[i].a == &o || pairs_[i].b == &o)
            return true;
    return false;
}

void CollisionWorld::update()
{
    for (CollisionObject2D *o = first_; o; o = o->next_)
        o->world_ = o->computeWorldShape();

    // 1. This frame's pairs. Walking the list in registration order produces
    //    them already sorted.
    int now = 0;
    for (CollisionObject2D *a = first_; a; a = a->next_)
    {
        if (!a->detects_ || !a->mask)
            continue;
        for (CollisionObject2D *b = first_; b; b = b->next_)
            if (b != a && (a->mask & b->layer) && CollisionObject2D::test(a->world_, a->shape, b->world_, b->shape))
            {
                DL_ASSERT(now < DL_OVERLAPS, "collision: more than %d overlapping pairs (raise DL_OVERLAPS)",
                          DL_OVERLAPS);
                scratch_[now++] = {a, b};
            }
    }

    // 2. Compare with last frame's (both sorted): what ended, what began.
    int ended = 0, began = 0;
    int i = 0, j = 0;
    while (i < count_ || j < now)
    {
        if (j == now || (i < count_ && before(pairs_[i], scratch_[j])))
            ended_[ended++] = pairs_[i++];
        else if (i == count_ || before(scratch_[j], pairs_[i]))
            began_[began++] = scratch_[j++];
        else
            i++, j++; // in both: still overlapping
    }

    // 3. Tell the detectors. Handlers may move nodes (seen next frame), queueFree
    //    (applied at the frame's end) or remove nodes from the tree (remove()
    //    above runs then), so each pair is checked against the list again first.
    for (int k = 0; k < ended; k++)
    {
        int at = find(ended_[k]);
        if (at < 0)
            continue; // already ended by a removal
        erase(at);
        emit(ended_[k], false);
    }
    for (int k = 0; k < began; k++)
    {
        const Pair &p = began_[k];
        if (p.a->registeredIn_ != this || p.b->registeredIn_ != this || find(p) >= 0)
            continue; // one of them left the tree during this pass
        insert(p);
        emit(p, true);
    }
}
