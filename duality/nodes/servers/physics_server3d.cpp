#include "duality/nodes/servers/physics_server3d.h"

#include "duality/core/assert.h"
#include "duality/core/memory/bump_allocator.h"
#include "duality/nodes/3d/physics/area3d.h"
#include "duality/nodes/3d/physics/character_body3d.h"
#include "duality/nodes/3d/physics/static_body3d.h"
#include "duality/nodes/tree/pausing.h"
#include "duality/nodes/tree/scene_tree.h"

#include <algorithm>

// --- The overlap pass (as PhysicsServer's: physics_server.cpp) -------------------------------

void PhysicsServer3D::add(CollisionObject3D &o)
{
    DL_ASSERT(!o.registeredIn_, "PhysicsServer3D: '%s' is already registered", o.name());
    o.registeredIn_ = this;
    o.serial_ = nextSerial_++;
    o.prev_ = last_;
    o.next_ = nullptr;
    (last_ ? last_->next_ : first_) = &o;
    last_ = &o;
    o.world_ = o.computeWorldShape();
    characterCount_ += o.rides_;
    o.worldInputs_.stamp = 0; // computed before it entered the tree, perhaps: again at the next update
}

void PhysicsServer3D::remove(CollisionObject3D &o, bool notify)
{
    // Its pairs end now; whoever detected it is told. A handler may remove other objects meanwhile,
    // so search again after each.
    for (int i = 0; i < count_;)
    {
        const OverlapPair p = pairs_[i];
        if (p.detector != &o && p.detected != &o)
        {
            i++;
            continue;
        }
        erase(i);
        if (notify && p.detected == &o && p.detector->registeredIn_)
            emit(p, false);
        i = 0;
    }
    characterCount_ -= o.rides_;
    if (characterCount_ > 0)
        for (CollisionObject3D *c = first_; c; c = c->next_)
            if (c->rides_ && c != &o && static_cast<CharacterBody3D *>(c)->floor_ == &o)
                static_cast<CharacterBody3D *>(c)->floor_ = nullptr;
    (o.prev_ ? o.prev_->next_ : first_) = o.next_;
    (o.next_ ? o.next_->prev_ : last_) = o.prev_;
    o.prev_ = o.next_ = nullptr;
    o.registeredIn_ = nullptr;
}

bool PhysicsServer3D::before(const OverlapPair &x, const OverlapPair &y)
{
    return x.detector->serial_ != y.detector->serial_ ? x.detector->serial_ < y.detector->serial_
                                                      : x.detected->serial_ < y.detected->serial_;
}

int PhysicsServer3D::find(const OverlapPair &p) const
{
    for (int i = 0; i < count_; i++)
        if (pairs_[i].detector == p.detector && pairs_[i].detected == p.detected)
            return i;
    return -1;
}

void PhysicsServer3D::insert(const OverlapPair &p)
{
    DL_ASSERT(count_ < DL_OVERLAPS, "3D collision: more than %d overlapping pairs (Project Settings > Engine limits > Overlapping pairs)", DL_OVERLAPS);
    int i = count_;
    while (i > 0 && before(p, pairs_[i - 1]))
    {
        pairs_[i] = pairs_[i - 1];
        i--;
    }
    pairs_[i] = p;
    count_++;
}

void PhysicsServer3D::erase(int index)
{
    for (int i = index; i + 1 < count_; i++)
        pairs_[i] = pairs_[i + 1];
    count_--;
}

void PhysicsServer3D::emit(const OverlapPair &p, bool entered)
{
    Area3D *a = p.detector->as<Area3D>();
    if (!a)
        return;
    if (Area3D *b = p.detected->as<Area3D>())
        (entered ? a->areaEntered : a->areaExited).emit(*b);
    else if (PhysicsBody3D *body = p.detected->as<PhysicsBody3D>())
        (entered ? a->bodyEntered : a->bodyExited).emit(*body);
}

bool PhysicsServer3D::isOverlapping(const CollisionObject3D &o) const
{
    for (int i = 0; i < count_; i++)
        if (pairs_[i].detector == &o || pairs_[i].detected == &o)
            return true;
    return false;
}

void PhysicsServer3D::update()
{
    step_++;
    for (CollisionObject3D *o = first_; o; o = o->next_)
    {
        if (!o->worldShapeCurrent())
        {
            o->world_ = o->computeWorldShape();
            o->rememberWorldShapeInputs();
        }
        o->worldHalf_ = CollisionObject3D::boundsHalf(o->world_, o->shape);
    }

    // Boxes apart on an axis (touching doesn't count, as in test()): no overlap, without the exact test.
    // A world boundary is endless.
    auto boxesApart = [](const CollisionObject3D &a, const CollisionObject3D &b) {
        if (a.shape == CollisionShape3D::WorldBoundary || b.shape == CollisionShape3D::WorldBoundary)
            return false;
        const Vector3 d = a.world_.centre - b.world_.centre, reach = a.worldHalf_ + b.worldHalf_;
        return abs(d.x) > reach.x || abs(d.y) > reach.y || abs(d.z) > reach.z;
    };

    // 1. This frame's pairs, already sorted by walking in registration order.
    int now = 0;
    for (CollisionObject3D *a = first_; a; a = a->next_)
    {
        if (!a->detects_ || !a->mask)
            continue;
        for (CollisionObject3D *b = first_; b; b = b->next_)
            if (b != a && (a->mask & b->layer) && !boxesApart(*a, *b) &&
                CollisionObject3D::test(a->world_, a->shape, b->world_, b->shape))
            {
                DL_ASSERT(now < DL_OVERLAPS, "3D collision: more than %d overlapping pairs (Project Settings > Engine limits > Overlapping pairs)",
                          DL_OVERLAPS);
                scratch_[now++] = {a, b};
            }
    }

    // 2. Compare with last frame's (both sorted): what ended, what began.
    int ended = 0, began = 0, i = 0, j = 0;
    while (i < count_ || j < now)
    {
        if (j == now || (i < count_ && before(pairs_[i], scratch_[j])))
        {
            // A detector that doesn't run hears nothing now: its pair stays as it was, and is compared again
            // on every frame until it runs.
            if (pausing::runs(*pairs_[i].detector))
                ended_[ended++] = pairs_[i];
            i++;
        }
        else if (i == count_ || before(scratch_[j], pairs_[i]))
        {
            if (pausing::runs(*scratch_[j].detector))
                began_[began++] = scratch_[j];
            j++;
        }
        else
            i++, j++; // in both: still overlapping
    }

    // 3. Tell the detectors; handlers may remove objects, so each pair is checked again first.
    for (int k = 0; k < ended; k++)
    {
        const int at = find(ended_[k]);
        if (at < 0)
            continue;
        erase(at);
        emit(ended_[k], false);
    }
    for (int k = 0; k < began; k++)
    {
        const OverlapPair &p = began_[k];
        if (p.detector->registeredIn_ != this || p.detected->registeredIn_ != this || find(p) >= 0)
            continue;
        insert(p);
        emit(p, true);
    }
}

// --- Queries ------------------------------------------------------------------------------

namespace {

using WorldShape = CollisionObject3D::WorldShape;

// Can a box of half size `e` moving from `from` by `motion` reach the target's bounding box at all?
bool mayReach(Vector3 from, Vector3 motion, Vector3 e, const WorldShape &target, CollisionShape3D kind)
{
    if (kind == CollisionShape3D::WorldBoundary)
        return true; // endless: no box to reject by
    const Vector3 t = CollisionObject3D::boundsHalf(target, kind);
    const Vector3 to = from + motion;
    auto axis = [&](fx12 f, fx12 g, fx12 ext, fx12 c, fx12 h) {
        return std::max(f, g) + ext >= c - h && std::min(f, g) - ext <= c + h;
    };
    return axis(from.x, to.x, e.x, target.centre.x, t.x) && axis(from.y, to.y, e.y, target.centre.y, t.y) &&
           axis(from.z, to.z, e.z, target.centre.z, t.z);
}

// A point (mover null) or a sphere or capsule moving against one object.
bool castAgainst(Vector3 from, Vector3 motion, const WorldShape &target, CollisionShape3D targetKind,
                 const WorldShape *mover, CollisionShape3D moverKind, CastHit3D &hit, StartInside start)
{
    if (targetKind == CollisionShape3D::WorldBoundary)
    {
        const fx12 reach = mover ? CollisionObject3D::extentAlong(*mover, moverKind, -target.up) : fx12(0);
        return castPointPlane(from, motion, reach, target.centre, target.up, hit, start);
    }
    if (targetKind == CollisionShape3D::Mesh)
    {
        if (!target.mesh)
            return false;
        const bool segment = mover && moverKind == CollisionShape3D::Capsule;
        return castMesh(*target.mesh, target.place, target.placeInverse, from, segment ? mover->halfAxis : Vector3{}, segment, motion,
                        mover ? mover->radius : fx12(0), hit, start);
    }
    const ConvexCore core = CollisionObject3D::core(target);
    const fx12 radius = target.radius + (mover ? mover->radius : fx12(0));
    if (mover && moverKind == CollisionShape3D::Capsule)
        return castSegmentCore(from, mover->halfAxis, motion, core, radius, hit, start);
    return castPointCore(from, motion, core, radius, hit, start);
}

} // namespace

PhysicsHit3D PhysicsServer3D::raycast(const RayQuery3D &q) const
{
    PhysicsHit3D best;
    const Vector3 motion = q.to - q.from;
    const StartInside start = q.hitFromInside ? StartInside::Block : StartInside::Ignore;
    for (CollisionObject3D *o = first_; o; o = o->next_)
    {
        if (o == q.exclude || !(q.mask & o->layer))
            continue;
        const bool isBody = o->is<PhysicsBody3D>(), isArea = o->is<Area3D>();
        if (!((isBody && q.bodies) || (isArea && q.areas)))
            continue;
        if (!mayReach(q.from, motion, {}, o->world_, o->shape))
            continue;
        CastHit3D hit;
        if (!castAgainst(q.from, motion, o->world_, o->shape, nullptr, o->shape, hit, start))
            continue;
        if (!best || hit.t < best.t)
            best = {o, hit.t, q.from + hit.travel, hit.normal};
    }
    return best;
}

PhysicsHit3D PhysicsServer3D::castShape(const WorldShape &shape, CollisionShape3D kind, Vector3 motion, int mask,
                                        const CollisionObject3D *exclude) const
{
    DL_ASSERT(kind == CollisionShape3D::Sphere || kind == CollisionShape3D::Capsule,
              "castShape: only a Sphere or a Capsule can move");
    PhysicsHit3D best;
    const Vector3 e = CollisionObject3D::boundsHalf(shape, kind);
    for (CollisionObject3D *o = first_; o; o = o->next_)
    {
        if (o == exclude || !(mask & o->layer) || !o->is<PhysicsBody3D>())
            continue;
        if (!mayReach(shape.centre, motion, e, o->world_, o->shape))
            continue;
        CastHit3D hit;
        if (!castAgainst(shape.centre, motion, o->world_, o->shape, &shape, kind, hit, StartInside::Block))
            continue;
        if (!best || hit.t < best.t)
            best = {o, hit.t, shape.centre + hit.travel, hit.normal};
    }
    return best;
}

int PhysicsServer3D::piecesNear(Vector3 lo, Vector3 hi, int mask, const CollisionObject3D *exclude, NearPiece *out,
                                int capacity) const
{
    DL_ASSERT(capacity <= DL_NEAR_PIECES, "piecesNear: capacity %d over DL_NEAR_PIECES", capacity);
    int count = 0;
    for (CollisionObject3D *o = first_; o; o = o->next_)
        if (o != exclude && (mask & o->layer) && o->is<PhysicsBody3D>())
            count += piecesOf(*o, lo, hi, out + count, capacity - count);
    return count;
}

int PhysicsServer3D::piecesOf(CollisionObject3D &o, Vector3 lo, Vector3 hi, NearPiece *out, int capacity)
{
    if (!mayReach((lo + hi) / 2, {}, (hi - lo) / 2, o.world_, o.shape))
        return 0;
    if (o.shape == CollisionShape3D::Mesh)
    {
        if (!o.world_.mesh)
            return 0;
        uint16_t triangles[DL_NEAR_PIECES];
        const int n = trianglesNear(*o.world_.mesh, o.world_.placeInverse, lo, hi, triangles, capacity);
        for (int i = 0; i < n; i++)
            out[i] = {&o, triangles[i]};
        return n;
    }
    DL_ASSERT(capacity > 0, "more than %d bodies and triangles near one moving body (Project Settings > Engine limits > Pieces near a body)",
              DL_NEAR_PIECES);
    out[0] = {&o, -1};
    return 1;
}

// --- Moving platforms (as PhysicsServer's: physics_server.cpp) --------------------------------

namespace {

bool withinCarry(Vector3 motion)
{
    constexpr int MOST = PhysicsServer3D::MAX_CARRY;
    return abs(motion.x) <= MOST && abs(motion.y) <= MOST && abs(motion.z) <= MOST;
}

// Stopped short of the whole motion, by more than the push-out's rounding.
bool fellShort(Vector3 done, Vector3 motion)
{
    constexpr int32_t ROUNDING = 8; // fx12 raw: 2 mm
    const Vector3 d = done - motion;
    return abs(d.x).raw() > ROUNDING || abs(d.y).raw() > ROUNDING || abs(d.z).raw() > ROUNDING;
}

} // namespace

// A static body that moved this frame, and the global transform it had.
struct PhysicsServer3D::MovedBody
{
    const MovedBody *next;
    StaticBody3D *body; // world_ is this frame's already
    Transform3D was;

    // How far the body's point that was at `p` moved.
    Vector3 motionAt(Vector3 p) const
    {
        const Transform3D &now = body->worldShape().place;
        if (now.basis == was.basis)
            return now.origin - was.origin;
        return now.origin + was.basis.carriedTo(now.basis, p - was.origin) - p;
    }
};

void PhysicsServer3D::carryCharacters(BumpAllocator &scratch)
{
    if (characterCount_ == 0)
        return;

    // Every moved body first, so that the characters are tested against this frame's places only.
    const size_t mark = scratch.used();
    const MovedBody *moved = nullptr;
    for (CollisionObject3D *o = first_; o; o = o->next_)
    {
        if (o->detects_ || o->rides_ || o->worldShapeCurrent())
            continue; // most bodies
        StaticBody3D *body = o->as<StaticBody3D>();
        if (!body)
            continue;
        const Transform3D was = o->world_.place;
        o->world_ = o->computeWorldShape();
        o->rememberWorldShapeInputs();
        if (o->world_.place != was)
            moved = scratch.make<MovedBody>(MovedBody{moved, body, was});
    }

    for (CollisionObject3D *o = first_; o; o = o->next_)
    {
        if (!o->rides_ || !pausing::runs(*o))
            continue;
        CharacterBody3D &c = static_cast<CharacterBody3D &>(*o);
        const bool slid = c.slid_;
        c.slid_ = c.crushed_ = false;

        // Moved since its own last move: by its parent, or put elsewhere by the game.
        Vector3 before = o->world_.centre;
        if (c.globalTransform().origin != before)
            o->world_ = o->computeWorldShape();
        const Vector3 drift = o->world_.centre - before;
        if (!withinCarry(drift))
            before = o->world_.centre;

        const Vector3 start = c.position;
        const MovedBody *floor = nullptr;
        if (slid && c.onFloor_)
        {
            for (const MovedBody *m = moved; m && c.floor_; m = m->next)
                if (m->body == c.floor_)
                    floor = m;
            // It rides by the centre of its round end on the floor. That point keeps its distance to the floor
            // as the floor tilts, so the body needs no setting down on it afterwards.
            const Vector3 axis = o->world_.halfAxis;
            const fx12 lean = c.floorNormal_.dot(axis);
            const Vector3 foot = before - (lean > 0 ? axis : lean < 0 ? -axis : Vector3{});
            const Vector3 motion = floor ? floor->motionAt(foot) : Vector3{};
            c.platformVelocity_ = withinCarry(motion) ? motion : Vector3{};
            // A character that something else moved this frame isn't carried: its parent is the platform or
            // moves with it, or the game put it somewhere.
            if (c.platformVelocity_ == Vector3{} || drift != Vector3{})
                floor = nullptr;
            else if (fellShort(c.shove(c.platformVelocity_, *floor->body), c.platformVelocity_) &&
                     c.isInside(*floor->body))
                c.crushed_ = true;
        }
        for (const MovedBody *m = moved; m; m = m->next)
            if (m != floor && (c.mask & m->body->layer))
                push(c, before, *m);
        if (c.position != start)
            c.tree()->propagateFrom(c);
    }
    scratch.rewind(mark);
}

void PhysicsServer3D::push(CharacterBody3D &character, Vector3 before, const MovedBody &mover)
{
    // Too far apart for any motion within MAX_CARRY: most pairs, before the turn's divisions.
    constexpr int REACH = 2 * MAX_CARRY; // the mover's motion, and the character's since `before`
    const WorldShape &me = character.worldShape();
    const Vector3 half = CollisionObject3D::boundsHalf(me, character.shape) + Vector3{REACH, REACH, REACH};
    if (!mayReach(me.centre, {}, half, mover.body->worldShape(), mover.body->shape))
        return;
    // As the mover sees it, it stays put and the character moves: from where the mover's motion would have
    // taken it, to where it is.
    const Vector3 motion = mover.motionAt(before);
    if (!withinCarry(motion))
        return;
    const Vector3 out = character.pushAlong(me.centre - (before + motion), *mover.body);
    if (out == Vector3{})
        return;
    if (fellShort(character.shove(out, *mover.body), out) && character.isInside(*mover.body))
        character.crushed_ = true;
}

template <class T>
int PhysicsServer3D::inSphere(Vector3 centre, fx12 radius, int mask, T **out, int capacity) const
{
    if (radius <= 0)
        return 0; // no size: touching doesn't count, so it overlaps nothing
    int count = 0;
    WorldShape ball;
    ball.centre = ball.corners[0] = centre;
    ball.radius = radius;
    ball.cornerCount = 1;
    for (CollisionObject3D *o = first_; o; o = o->next_)
    {
        if (!(mask & o->layer) || !mayReach(centre, {}, {radius, radius, radius}, o->world_, o->shape))
            continue;
        T *found = o->as<T>();
        if (!found || !CollisionObject3D::test(ball, CollisionShape3D::Sphere, o->world_, o->shape))
            continue;
        if (count < capacity)
            out[count] = found;
        count++;
    }
    return count;
}

int PhysicsServer3D::bodiesInSphere(Vector3 centre, fx12 radius, int mask, PhysicsBody3D **out, int capacity) const
{
    return inSphere(centre, radius, mask, out, capacity);
}

int PhysicsServer3D::areasInSphere(Vector3 centre, fx12 radius, int mask, Area3D **out, int capacity) const
{
    return inSphere(centre, radius, mask, out, capacity);
}
