#include "duality/nodes/tree/physics_server.h"

#include "duality/core/assert.h"
#include "duality/core/math/sweep.h"
#include "duality/nodes/2d/physics_body2d.h"

#include <algorithm>
#include <cstdint>

// --- The overlap pass ------------------------------------------------------------------

void PhysicsServer::add(CollisionObject2D &o)
{
    DL_ASSERT(!o.registeredIn_, "PhysicsServer: '%s' is already registered", o.name());
    o.registeredIn_ = this;
    o.serial_ = nextSerial_++;
    o.prev_ = last_;
    o.next_ = nullptr;
    (last_ ? last_->next_ : first_) = &o;
    last_ = &o;
    o.world_ = o.computeWorldShape();
}

void PhysicsServer::remove(CollisionObject2D &o, bool notify)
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

bool PhysicsServer::before(const Pair &x, const Pair &y)
{
    return x.a->serial_ != y.a->serial_ ? x.a->serial_ < y.a->serial_ : x.b->serial_ < y.b->serial_;
}

int PhysicsServer::find(const Pair &p) const
{
    for (int i = 0; i < count_; i++)
        if (pairs_[i].a == p.a && pairs_[i].b == p.b)
            return i;
    return -1;
}

void PhysicsServer::insert(const Pair &p)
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

void PhysicsServer::erase(int index)
{
    for (int i = index; i + 1 < count_; i++)
        pairs_[i] = pairs_[i + 1];
    count_--;
}

void PhysicsServer::emit(const Pair &p, bool entered)
{
    // Only areas are told: about areas, and about bodies.
    Area2D *a = p.a->as<Area2D>();
    if (!a)
        return;
    if (Area2D *b = p.b->as<Area2D>())
        (entered ? a->areaEntered : a->areaExited).emit(*b);
    else if (PhysicsBody2D *body = p.b->as<PhysicsBody2D>())
        (entered ? a->bodyEntered : a->bodyExited).emit(*body);
}

bool PhysicsServer::isOverlapping(const CollisionObject2D &o) const
{
    for (int i = 0; i < count_; i++)
        if (pairs_[i].a == &o || pairs_[i].b == &o)
            return true;
    return false;
}

void PhysicsServer::update()
{
    step_++;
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

// --- Queries ------------------------------------------------------------------------------

namespace {

using WorldShape = CollisionObject2D::WorldShape;

// The target grown by the moving shape (sweep.h): the moving shape's centre then
// touches it exactly when the shapes touch. A ray is a moving point.
RoundedBox grow(const WorldShape &target, CollisionShape targetKind, const WorldShape *mover, CollisionShape moverKind)
{
    RoundedBox box{target.centre, {}, 0};
    if (targetKind == CollisionShape::Rect)
        box.half = target.half;
    else
        box.radius = target.radius;
    if (!mover)
        return box;
    if (moverKind == CollisionShape::Rect)
        box.half += mover->half;
    else
        box.radius += mover->radius;
    return box;
}

// Half the extent of a shape's bounding box.
// Sweep against one object: a rounded box, or a world boundary.
bool sweepAgainst(Vector2 from, Vector2 motion, const WorldShape &target, CollisionShape targetKind,
                  const WorldShape *mover, CollisionShape moverKind, SweepHit &hit, SweepStart start)
{
    if (targetKind == CollisionShape::WorldBoundary)
    {
        const fx12 reach = mover ? CollisionObject2D::extentAlong(*mover, moverKind, target.normal) : fx12(0);
        return sweepHalfPlane(from, motion, reach, {target.centre, target.normal}, hit, start);
    }
    return sweepPoint(from, motion, grow(target, targetKind, mover, moverKind), hit, start);
}

Vector2 extent(const WorldShape &w, CollisionShape kind)
{
    return kind == CollisionShape::Rect ? w.half : Vector2{w.radius, w.radius};
}

// Can a box moving from `from` by `motion` with half extent `e` reach the target's
// bounding box at all? (A cheap test before the exact one.)
bool mayReach(Vector2 from, Vector2 motion, Vector2 e, const WorldShape &target, CollisionShape kind)
{
    if (kind == CollisionShape::WorldBoundary)
        return true; // infinite: no box to reject by
    const Vector2 t = extent(target, kind);
    const fx12 x0 = std::min(from.x, from.x + motion.x) - e.x, x1 = std::max(from.x, from.x + motion.x) + e.x;
    const fx12 y0 = std::min(from.y, from.y + motion.y) - e.y, y1 = std::max(from.y, from.y + motion.y) + e.y;
    return x1 >= target.centre.x - t.x && x0 <= target.centre.x + t.x && y1 >= target.centre.y - t.y &&
           y0 <= target.centre.y + t.y;
}

} // namespace

PhysicsHit PhysicsServer::raycast(const RayQuery &q) const
{
    PhysicsHit best;
    const Vector2 motion = q.to - q.from;
    const SweepStart start = q.hitFromInside ? SweepStart::Block : SweepStart::Ignore;
    for (CollisionObject2D *o = first_; o; o = o->next_)
    {
        if (o == q.exclude || !(q.mask & o->layer))
            continue;
        const bool isBody = o->is<PhysicsBody2D>(), isArea = o->is<Area2D>();
        if (!((isBody && q.bodies) || (isArea && q.areas)))
            continue;
        if (!mayReach(q.from, motion, {}, o->world_, o->shape))
            continue;
        SweepHit hit;
        if (!sweepAgainst(q.from, motion, o->world_, o->shape, nullptr, o->shape, hit, start))
            continue;
        if (!best || hit.t < best.t)
            best = {o, hit.t, q.from + motion * hit.t, hit.normal};
    }
    return best;
}

PhysicsHit PhysicsServer::castShape(const WorldShape &shape, CollisionShape kind, Vector2 motion, int mask,
                                    const CollisionObject2D *exclude) const
{
    DL_ASSERT(kind != CollisionShape::WorldBoundary, "castShape: a world boundary can't move");
    PhysicsHit best;
    const Vector2 e = extent(shape, kind);
    for (CollisionObject2D *o = first_; o; o = o->next_)
    {
        if (o == exclude || !(mask & o->layer) || !o->is<PhysicsBody2D>())
            continue;
        if (!mayReach(shape.centre, motion, e, o->world_, o->shape))
            continue;
        SweepHit hit;
        if (!sweepAgainst(shape.centre, motion, o->world_, o->shape, &shape, kind, hit, SweepStart::Block))
            continue;
        if (!best || hit.t < best.t)
            best = {o, hit.t, shape.centre + motion * hit.t, hit.normal};
    }
    return best;
}
