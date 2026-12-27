#include "duality/nodes/servers/physics_server.h"

#include "duality/core/assert.h"
#include "duality/core/math/geometry/point_cast.h"
#include "duality/core/math/scalar/scalar.h"
#include "duality/core/memory/bump_allocator.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/2d/physics/physics_body2d.h"
#include "duality/nodes/2d/physics/static_body2d.h"
#include "duality/nodes/tree/pausing.h"
#include "duality/nodes/tree/scene_tree.h"

#include <algorithm>
#include <climits>
#include <cstdint>

// --- The overlap pass ------------------------------------------------------------------

void PhysicsServer::add(CollisionObject2D &o)
{
    DL_ASSERT(!o.registeredIn_, "PhysicsServer: '%s' is already registered", o.name());
    o.registeredIn_ = this;
    o.serial_ = nextSerial_++;
    o.next_ = nullptr;
    (last_ ? last_->next_ : first_) = &o;
    last_ = &o;
    o.xNext_ = xFirst_; // first in the x list; the next pass sorts it into place
    xFirst_ = &o;
    o.world_ = o.computeWorldShape();
    characterCount_ += o.rides_;
    if (Area2D *area = o.as<Area2D>())
        area->touched_ = area->touching_ = {}; // bits left from a tree it was in before
}

namespace {

// Takes `o` out of a singly linked list: a walk from its head, as objects leave the tree seldom
// (and in a scene's unload mostly in registration order, so near the head).
void unlink(CollisionObject2D *&head, CollisionObject2D &o, CollisionObject2D *CollisionObject2D::*link,
            CollisionObject2D **last = nullptr)
{
    CollisionObject2D *before = nullptr;
    for (CollisionObject2D *p = head; p != &o; p = p->*link)
        before = p;
    (before ? before->*link : head) = o.*link;
    if (last && *last == &o)
        *last = before;
    o.*link = nullptr;
}

} // namespace

void PhysicsServer::remove(CollisionObject2D &o, bool notify)
{
    // Its pairs end now; whoever detected it is told (it is leaving, so it isn't).
    // A handler may remove other objects meanwhile, so search again after each.
    for (int i = 0; i < count_;)
    {
        OverlapPair p = pairs_[i];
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
        for (CollisionObject2D *c = first_; c; c = c->next_)
            if (c->rides_ && c != &o && static_cast<CharacterBody2D *>(c)->floor_ == &o)
                static_cast<CharacterBody2D *>(c)->floor_ = nullptr;
    unlink(first_, o, &CollisionObject2D::next_, &last_);
    unlink(xFirst_, o, &CollisionObject2D::xNext_);
    o.registeredIn_ = nullptr;
}

bool PhysicsServer::before(const OverlapPair &x, const OverlapPair &y)
{
    return x.detector->serial_ != y.detector->serial_ ? x.detector->serial_ < y.detector->serial_ : x.detected->serial_ < y.detected->serial_;
}

int PhysicsServer::find(const OverlapPair &p) const
{
    for (int i = 0; i < count_; i++)
        if (pairs_[i].detector == p.detector && pairs_[i].detected == p.detected)
            return i;
    return -1;
}

void PhysicsServer::insert(const OverlapPair &p)
{
    DL_ASSERT(count_ < DL_OVERLAPS, "collision: more than %d overlapping pairs (Project Settings > Engine limits > Overlapping pairs)", DL_OVERLAPS);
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

void PhysicsServer::emit(const OverlapPair &p, bool entered)
{
    // Only areas are told: about areas, and about bodies.
    Area2D *a = p.detector->as<Area2D>();
    if (!a)
        return;
    if (Area2D *b = p.detected->as<Area2D>())
        (entered ? a->areaEntered : a->areaExited).emit(*b);
    else if (PhysicsBody2D *body = p.detected->as<PhysicsBody2D>())
        (entered ? a->bodyEntered : a->bodyExited).emit(*body);
}

bool PhysicsServer::isOverlapping(const CollisionObject2D &o) const
{
    for (int i = 0; i < count_; i++)
        if (pairs_[i].detector == &o || pairs_[i].detected == &o)
            return true;
    if (const Area2D *area = o.as<Area2D>())
        for (int l = 0; l < tileLayerCount_; l++)
            if (area->touched_.get(l))
                return true;
    return false;
}

// The bounding box's edges on x, for the sweep. A world boundary is endless.
fx12 PhysicsServer::leftEdge(const CollisionObject2D &o)
{
    return o.shape == CollisionShape::WorldBoundary ? fx12::fromRaw(INT32_MIN) : o.world_.centre.x - o.worldHalf_.x;
}

fx12 PhysicsServer::rightEdge(const CollisionObject2D &o)
{
    return o.shape == CollisionShape::WorldBoundary ? fx12::fromRaw(INT32_MAX) : o.world_.centre.x + o.worldHalf_.x;
}

void PhysicsServer::sortByLeftEdge()
{
    // Insertion sort: `sorted` ends the part already in order. An object out of place goes back in
    // after the last one whose edge isn't beyond its own (stable), found from the head.
    CollisionObject2D *sorted = xFirst_;
    while (CollisionObject2D *o = sorted ? sorted->xNext_ : nullptr)
    {
        const fx12 key = leftEdge(*o);
        if (!(key < leftEdge(*sorted)))
        {
            sorted = o;
            continue;
        }
        sorted->xNext_ = o->xNext_;
        if (key < leftEdge(*xFirst_))
        {
            o->xNext_ = xFirst_;
            xFirst_ = o;
            continue;
        }
        CollisionObject2D *p = xFirst_; // stops before `sorted` at the latest: its edge is beyond
        while (!(key < leftEdge(*p->xNext_)))
            p = p->xNext_;
        o->xNext_ = p->xNext_;
        p->xNext_ = o;
    }
}

void PhysicsServer::update()
{
    step_++;
    for (CollisionObject2D *o = first_; o; o = o->next_)
    {
        o->world_ = o->computeWorldShape();
        o->worldHalf_ = CollisionObject2D::boundsHalf(o->world_, o->shape);
    }
    // Boxes apart on an axis (touching doesn't count, as in test()): no overlap, without the exact test.
    // A world boundary is endless.
    auto boxesApart = [](const CollisionObject2D &a, const CollisionObject2D &b) {
        if (a.shape == CollisionShape::WorldBoundary || b.shape == CollisionShape::WorldBoundary)
            return false;
        const Vector2 d = a.world_.centre - b.world_.centre, reach = a.worldHalf_ + b.worldHalf_;
        return abs(d.x) > reach.x || abs(d.y) > reach.y;
    };

    // 1. This frame's pairs: each object against those after it in the x list whose left edge is
    //    within its right edge (touching counts here, as boxesApart lets it through), both ways.
    //    Sorted by registration afterwards, as the brute-force walk produced them.
    sortByLeftEdge();
    int now = 0;
    auto consider = [&](CollisionObject2D &a, CollisionObject2D &b) {
        if (a.detects_ && (a.mask & b.layer) && !boxesApart(a, b) &&
            CollisionObject2D::test(a.world_, a.shape, b.world_, b.shape))
        {
            DL_ASSERT(now < DL_OVERLAPS, "collision: more than %d overlapping pairs (Project Settings > Engine limits > Overlapping pairs)",
                      DL_OVERLAPS);
            scratch_[now++] = {&a, &b};
        }
    };
    for (CollisionObject2D *a = xFirst_; a; a = a->xNext_)
    {
        const fx12 right = rightEdge(*a);
        for (CollisionObject2D *b = a->xNext_; b && leftEdge(*b) <= right; b = b->xNext_)
        {
            consider(*a, *b);
            consider(*b, *a);
        }
    }
    std::sort(scratch_, scratch_ + now, before);

    const bool tilesToTell = findTouchedTiles(); // from the same shapes, before a handler can move anything

    // 2. Compare with last frame's (both sorted): what ended, what began.
    int ended = 0, began = 0;
    int i = 0, j = 0;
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
        const OverlapPair &p = began_[k];
        if (p.detector->registeredIn_ != this || p.detected->registeredIn_ != this || find(p) >= 0)
            continue; // one of them left the tree during this pass
        insert(p);
        emit(p, true);
    }
    if (tilesToTell) // on most frames of most games, no area has
    {
        tellTouchedTiles(false);
        tellTouchedTiles(true);
    }
}

// --- Queries ------------------------------------------------------------------------------

namespace {

using WorldShape = CollisionObject2D::WorldShape;

// What a query casts against, as point_cast.h knows it: an axis-aligned rounded box
// (circles and unrotated rectangles: the fast path), or a convex polygon grown by a
// radius; and whether it is one-way.
struct CastTarget
{
    bool box = true;
    RoundedBox rounded;                       // box
    Vector2 points[MAX_POLYGON_POINTS];       // polygon
    int count = 0;
    fx12 radius;
    bool oneWay = false;
    Vector2 up;
};

CastTarget targetOf(const WorldShape &w, CollisionShape kind)
{
    CastTarget t;
    t.oneWay = w.oneWay;
    t.up = w.up;
    if (w.pointCount)
    {
        t.box = false;
        t.count = CollisionObject2D::outline(w, kind, t.points, t.radius);
        return t;
    }
    t.rounded = {w.centre, kind == CollisionShape::Rect ? w.half : Vector2{}, kind == CollisionShape::Rect ? fx12(0) : w.radius};
    return t;
}

CastTarget targetOf(const TileShapeInWorld &s)
{
    CastTarget t;
    t.oneWay = s.oneWay;
    t.up = s.up;
    if (s.box)
    {
        const Vector2 a = s.points[0], c = s.points[2];
        t.rounded = {(a + c) / 2, {abs(c.x - a.x) / 2, abs(c.y - a.y) / 2}, s.radius};
        return t;
    }
    if (s.count == 1)
    {
        t.rounded = {s.points[0], {}, s.radius};
        return t;
    }
    t.box = false;
    t.count = s.count;
    t.radius = s.radius;
    for (int i = 0; i < s.count; i++)
        t.points[i] = s.points[i];
    return t;
}

// A one-way shape blocks a motion onto its open side, from outside (or from less
// than ONE_WAY_MARGIN inside: a body resting on it).
bool oneWayBlocks(const CastHit &hit, Vector2 motion, Vector2 up)
{
    return hit.normal.dot(up) > 0 && motion.dot(up) < 0 &&
           (hit.t > 0 || hit.depth <= CollisionObject2D::ONE_WAY_MARGIN);
}

// The target grown by the moving shape (point_cast.h): the moving shape's centre then
// touches it exactly when the shapes touch. A ray is a moving point.
bool castAgainstTarget(Vector2 from, Vector2 motion, const CastTarget &target, const WorldShape *mover,
                 CollisionShape moverKind, CastHit &hit, StartInside start)
{
    bool touched;
    if (target.box && (!mover || !mover->pointCount))
    {
        RoundedBox grown = target.rounded;
        if (mover && moverKind == CollisionShape::Rect)
            grown.half += mover->half;
        else if (mover)
            grown.radius += mover->radius;
        touched = castPoint(from, motion, grown, hit, start);
    }
    else
    {
        // The general case: the target's polygon plus the mover's, negated, around
        // the mover's centre (point_cast.h).
        Vector2 targetPoints[MAX_POLYGON_POINTS], moverPoints[MAX_POLYGON_POINTS], sum[MAX_SUM_POINTS];
        int nt;
        fx12 rt;
        if (target.box)
        {
            const RoundedBox &b = target.rounded;
            rt = b.radius;
            if (b.half == Vector2{})
            {
                targetPoints[0] = b.centre;
                nt = 1;
            }
            else
            {
                targetPoints[0] = b.centre + Vector2{-b.half.x, -b.half.y};
                targetPoints[1] = b.centre + Vector2{b.half.x, -b.half.y};
                targetPoints[2] = b.centre + Vector2{b.half.x, b.half.y};
                targetPoints[3] = b.centre + Vector2{-b.half.x, b.half.y};
                nt = 4;
            }
        }
        else
        {
            nt = target.count;
            rt = target.radius;
            for (int i = 0; i < nt; i++)
                targetPoints[i] = target.points[i];
        }
        int nm = 1;
        fx12 rm;
        moverPoints[0] = {};
        if (mover)
        {
            nm = CollisionObject2D::outline(*mover, moverKind, moverPoints, rm);
            for (int i = 0; i < nm; i++)
                moverPoints[i] = mover->centre - moverPoints[i];
        }
        const int n = minkowskiSum(targetPoints, nt, moverPoints, nm, sum);
        touched = castPointPolygon(from, motion, sum, n, rt + rm, hit, start);
    }
    return touched && (!target.oneWay || oneWayBlocks(hit, motion, target.up));
}

// Cast against one object: a convex shape, or a world boundary.
bool castAgainst(Vector2 from, Vector2 motion, const WorldShape &target, CollisionShape targetKind,
                  const WorldShape *mover, CollisionShape moverKind, CastHit &hit, StartInside start)
{
    if (targetKind == CollisionShape::WorldBoundary)
    {
        const fx12 reach = mover ? CollisionObject2D::extentAlong(*mover, moverKind, target.up) : fx12(0);
        return castPointHalfPlane(from, motion, reach, {target.centre, target.up}, hit, start) &&
               (!target.oneWay || oneWayBlocks(hit, motion, target.up));
    }
    return castAgainstTarget(from, motion, targetOf(target, targetKind), mover, moverKind, hit, start);
}

// Can a box moving from `from` by `motion` with half extent `e` reach the target's
// bounding box at all? (A cheap test before the exact one.)
bool mayReach(Vector2 from, Vector2 motion, Vector2 e, const WorldShape &target, CollisionShape kind)
{
    if (kind == CollisionShape::WorldBoundary)
        return true; // infinite: no box to reject by
    const Vector2 t = CollisionObject2D::boundsHalf(target, kind);
    const fx12 x0 = std::min(from.x, from.x + motion.x) - e.x, x1 = std::max(from.x, from.x + motion.x) + e.x;
    const fx12 y0 = std::min(from.y, from.y + motion.y) - e.y, y1 = std::max(from.y, from.y + motion.y) + e.y;
    return x1 >= target.centre.x - t.x && x0 <= target.centre.x + t.x && y1 >= target.centre.y - t.y &&
           y0 <= target.centre.y + t.y;
}

} // namespace

// --- Tile map layers -------------------------------------------------------------------------

void PhysicsServer::addTileLayer(TileMapLayer &layer)
{
    DL_ASSERT(tileLayerCount_ < MAX_TILE_LAYERS, "PhysicsServer: more than %d tile map layers (Project Settings > Engine limits > TileMapLayers)",
              MAX_TILE_LAYERS);
    tileLayers_[tileLayerCount_++] = &layer;
}

int PhysicsServer::tileLayerIndex(const TileMapLayer &layer) const
{
    for (int i = 0; i < tileLayerCount_; i++)
        if (tileLayers_[i] == &layer)
            return i;
    return -1;
}

void PhysicsServer::removeTileLayer(TileMapLayer &layer)
{
    // The areas on its tiles are told now. A handler may remove areas and other layers, so
    // start over after each.
    for (CollisionObject2D *o = first_; o;)
    {
        Area2D *area = o->detects_ ? o->as<Area2D>() : nullptr;
        const int i = tileLayerIndex(layer);
        if (!area || i < 0 || !area->touched_.get(i))
        {
            o = o->next_;
            continue;
        }
        area->touched_.set(i, false);
        area->tilesExited.emit(layer);
        o = first_;
    }
    const int i = tileLayerIndex(layer);
    if (i < 0)
        return;
    for (int k = i; k + 1 < tileLayerCount_; k++)
        tileLayers_[k] = tileLayers_[k + 1];
    tileLayerCount_--;
    // The layers after it moved down one, and so do the areas' bits.
    for (CollisionObject2D *o = first_; o; o = o->next_)
        if (Area2D *area = o->detects_ ? o->as<Area2D>() : nullptr)
            for (Area2D::TileLayerBits *bits : {&area->touched_, &area->touching_})
            {
                for (int k = i; k < tileLayerCount_; k++)
                    bits->set(k, bits->get(k + 1));
                bits->set(tileLayerCount_, false);
            }
}

bool PhysicsServer::cellRange(const TileMapLayer &layer, Vector2 lo, Vector2 hi, int &x0, int &y0, int &x1, int &y1)
{
    if (!layer.map())
        return false;
    const int size = layer.map()->tileSet().tileSize();
    const Vector2 origin = layer.parentTransform() * layer.position; // the map's top-left corner (rotation ignored)
    // Pixels from the corner, rounded down (an arithmetic shift floors), then cells.
    x0 = floorDiv((lo.x - origin.x).raw() >> 12, size);
    y0 = floorDiv((lo.y - origin.y).raw() >> 12, size);
    x1 = floorDiv((hi.x - origin.x).raw() >> 12, size);
    y1 = floorDiv((hi.y - origin.y).raw() >> 12, size);
    x0 = std::max(x0, 0);
    y0 = std::max(y0, 0);
    x1 = std::min(x1, layer.map()->width() - 1);
    y1 = std::min(y1, layer.map()->height() - 1);
    return x0 <= x1 && y0 <= y1;
}

int PhysicsServer::tileShapes(const TileMapLayer &layer, MapCell cell, const TileCollisionShape *&first)
{
    if (!layer.collisionEnabled || !layer.map())
        return 0;
    return layer.map()->tileSet().collisionShapes(layer.cellTile(cell), first);
}

TileShapeInWorld PhysicsServer::tileShapeInWorld(const TileMapLayer &layer, MapCell cell, const TileCollisionShape &shape)
{
    const int size = layer.map()->tileSet().tileSize();
    const bool fx = layer.cellFlipX(cell), fy = layer.cellFlipY(cell);
    const Vector2 corner = layer.parentTransform() * layer.position + Vector2{cell.x * size, cell.y * size};
    constexpr int UNIT = TileCollisionShape::UNIT; // 1/16 px: raw fx12 is that << 8
    TileShapeInWorld w;
    w.count = shape.pointCount;
    w.radius = fx12::fromRaw(int32_t(shape.radius) << 8);
    w.box = shape.box;
    w.oneWay = shape.oneWay;
    w.up = {0, fy ? 1 : -1};
    for (int i = 0; i < w.count; i++)
    {
        int x = shape.points[i][0], y = shape.points[i][1];
        if (fx)
            x = size * UNIT - x;
        if (fy)
            y = size * UNIT - y;
        w.points[i] = corner + Vector2{fx12::fromRaw(x << 8), fx12::fromRaw(y << 8)};
    }
    if (fx != fy) // one mirror reverses the order: put it back in the positive sense
        for (int i = 0, j = w.count - 1; i < j; i++, j--)
        {
            const Vector2 t = w.points[i];
            w.points[i] = w.points[j];
            w.points[j] = t;
        }
    return w;
}

// --- Areas over tiles ------------------------------------------------------------------------

bool PhysicsServer::detectsTiles(const Area2D &area, const TileMapLayer &layer)
{
    return (area.mask & layer.collisionLayer) && layer.collisionEnabled && layer.map() &&
           layer.map()->tileSet().hasAreaShapes() && area.shape != CollisionShape::WorldBoundary;
}

bool PhysicsServer::touchesAreaTile(const Area2D &area, const TileMapLayer &layer, MapCell cell)
{
    const TileCollisionShape *shapes;
    const int n = tileShapes(layer, cell, shapes);
    for (int k = 0; k < n; k++)
    {
        if (!shapes[k].area)
            continue;
        // The tile's shape as an object's: a rectangle, a circle, or an outline with a radius
        // (what a Capsule is).
        const TileShapeInWorld s = tileShapeInWorld(layer, cell, shapes[k]);
        WorldShape w;
        CollisionShape kind = CollisionShape::Capsule;
        w.radius = s.radius;
        if (s.box)
        {
            const Vector2 a = s.points[0], c = s.points[2];
            kind = CollisionShape::Rect;
            w.centre = (a + c) / 2;
            w.half = {abs(c.x - a.x) / 2, abs(c.y - a.y) / 2};
        }
        else if (s.count == 1)
        {
            kind = CollisionShape::Circle;
            w.centre = s.points[0];
        }
        else
        {
            w.centre = s.points[0]; // any point near: test() measures the outline from it
            w.pointCount = uint8_t(s.count);
            for (int i = 0; i < s.count; i++)
                w.points[i] = s.points[i];
        }
        if (CollisionObject2D::test(area.world_, area.shape, w, kind))
            return true;
    }
    return false;
}

namespace {

// Calls f(cell) for each cell of the range whose tile has an area shape, until f returns true; returns
// whether it did. An area can cover hundreds of cells, nearly all of them empty or the same few solid
// tiles, so those cost one comparison. `loadedOnly`: skips a streamed map's missing chunks and sets
// `skipped`.
template <class F>
bool forEachAreaCell(const TileMapData &map, int x0, int y0, int x1, int y1, bool loadedOnly, bool &skipped, F f)
{
    const TileSet &tiles = map.tileSet();
    int plainTile = -1; // the last tile seen without an area shape
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
        {
            if (loadedOnly && map.streamed() && !map.cellLoaded(x, y))
            {
                skipped = true;
                continue;
            }
            const int tile = tile_cell::tile(map.cell(x, y));
            if (tile == plainTile || tile < 0)
                continue;
            const TileCollisionShape *shapes;
            const int n = tiles.collisionShapes(tile, shapes);
            int k = 0;
            while (k < n && !shapes[k].area)
                k++;
            if (k == n)
                plainTile = tile;
            else if (f(MapCell{x, y}))
                return true;
        }
    return false;
}

} // namespace

// `before`: the answer to keep where part of a streamed map isn't loaded. Reading it here would read
// the card every frame for each area far from the camera.
bool PhysicsServer::touchesTiles(const Area2D &area, const TileMapLayer &layer, bool before)
{
    int x0, y0, x1, y1;
    const Vector2 half = CollisionObject2D::boundsHalf(area.world_, area.shape);
    if (!cellRange(layer, area.world_.centre - half, area.world_.centre + half, x0, y0, x1, y1))
        return false;
    bool skipped = false;
    if (forEachAreaCell(*layer.map(), x0, y0, x1, y1, /*loadedOnly=*/true, skipped,
                        [&](MapCell cell) { return touchesAreaTile(area, layer, cell); }))
        return true;
    return skipped && before;
}

bool PhysicsServer::findTouchedTiles()
{
    bool toTell = false;
    for (CollisionObject2D *o = first_; o; o = o->next_)
    {
        Area2D *area = o->detects_ ? o->as<Area2D>() : nullptr;
        if (!area)
            continue;
        if (!pausing::runs(*area))
        {
            area->touching_ = area->touched_; // it hears nothing now, and is compared again once it runs
            continue;
        }
        const bool listening = area->tilesEntered.connectionCount() || area->tilesExited.connectionCount();
        if (!listening && !area->touched_.any())
        {
            area->touching_ = {};
            continue;
        }
        for (int l = 0; l < tileLayerCount_; l++)
        {
            const bool before = area->touched_.get(l);
            const bool now = listening && detectsTiles(*area, *tileLayers_[l]) && touchesTiles(*area, *tileLayers_[l], before);
            area->touching_.set(l, now);
            toTell = toTell || now != before;
        }
    }
    return toTell;
}

void PhysicsServer::tellTouchedTiles(bool entered)
{
    // A handler may remove areas and layers, so start over after each. That ends: every round
    // settles one bit, and only findTouchedTiles sets touching_.
    for (CollisionObject2D *o = first_; o;)
    {
        Area2D *area = o->detects_ ? o->as<Area2D>() : nullptr;
        int l = 0;
        while (area && l < tileLayerCount_ &&
               (area->touching_.get(l) != entered || area->touched_.get(l) == entered))
            l++;
        if (!area || l == tileLayerCount_)
        {
            o = o->next_;
            continue;
        }
        area->touched_.set(l, entered);
        (entered ? area->tilesEntered : area->tilesExited).emit(*tileLayers_[l]);
        o = first_;
    }
}

int PhysicsServer::areaTilesTouched(const Area2D &area, const TileMapLayer &layer, MapCell *out, int capacity) const
{
    int x0, y0, x1, y1, count = 0;
    const Vector2 half = CollisionObject2D::boundsHalf(area.world_, area.shape);
    if (!detectsTiles(area, layer) ||
        !cellRange(layer, area.world_.centre - half, area.world_.centre + half, x0, y0, x1, y1))
        return 0;
    bool skipped = false;
    forEachAreaCell(*layer.map(), x0, y0, x1, y1, /*loadedOnly=*/false, skipped, [&](MapCell cell) {
        if (touchesAreaTile(area, layer, cell))
        {
            if (count < capacity)
                out[count] = cell;
            count++;
        }
        return false;
    });
    return count;
}

// --- Casts against tiles ---------------------------------------------------------------------

void PhysicsServer::castAgainstTiles(Vector2 from, Vector2 motion, Vector2 extent, const WorldShape *mover,
                               CollisionShape moverKind, int mask, bool solid, bool areas, StartInside start,
                               PhysicsHit &best) const
{
    const Vector2 lo{std::min(from.x, from.x + motion.x) - extent.x, std::min(from.y, from.y + motion.y) - extent.y};
    const Vector2 hi{std::max(from.x, from.x + motion.x) + extent.x, std::max(from.y, from.y + motion.y) + extent.y};
    for (int l = 0; l < tileLayerCount_; l++)
    {
        TileMapLayer &layer = *tileLayers_[l];
        if (!(mask & layer.collisionLayer) || !layer.collisionEnabled || !layer.map() ||
            !layer.map()->tileSet().hasCollision())
            continue;
        int x0, y0, x1, y1;
        if (!cellRange(layer, lo, hi, x0, y0, x1, y1))
            continue;
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++)
            {
                const TileCollisionShape *shapes;
                const int n = tileShapes(layer, {x, y}, shapes);
                for (int k = 0; k < n; k++)
                {
                    if (!(shapes[k].area ? areas : solid))
                        continue;
                    CastHit hit;
                    if (!castAgainstTarget(from, motion, targetOf(tileShapeInWorld(layer, {x, y}, shapes[k])), mover,
                                     moverKind, hit, start))
                        continue;
                    if (!best || hit.t < best.t)
                        best = {&layer, {x, y}, hit.t, from + motion * hit.t, hit.normal};
                }
            }
    }
}

// --- Queries ------------------------------------------------------------------------------

PhysicsHit PhysicsServer::raycast(const RayQuery &q) const
{
    PhysicsHit best;
    const Vector2 motion = q.to - q.from;
    const StartInside start = q.hitFromInside ? StartInside::Block : StartInside::Ignore;
    for (CollisionObject2D *o = first_; o; o = o->next_)
    {
        if (o == q.exclude || !(q.mask & o->layer))
            continue;
        const bool isBody = o->is<PhysicsBody2D>(), isArea = o->is<Area2D>();
        if (!((isBody && q.bodies) || (isArea && q.areas)))
            continue;
        if (!mayReach(q.from, motion, {}, o->world_, o->shape))
            continue;
        CastHit hit;
        if (!castAgainst(q.from, motion, o->world_, o->shape, nullptr, o->shape, hit, start))
            continue;
        if (!best || hit.t < best.t)
            best = {o, {}, hit.t, q.from + motion * hit.t, hit.normal};
    }
    if (q.bodies || q.areas)
        castAgainstTiles(q.from, motion, {}, nullptr, CollisionShape::Circle, q.mask, q.bodies, q.areas, start, best);
    return best;
}

PhysicsHit PhysicsServer::castShape(const WorldShape &shape, CollisionShape kind, Vector2 motion, int mask,
                                    const CollisionObject2D *exclude, bool bodies, bool areas,
                                    const CollisionObject2D *alsoExclude, bool passRiders) const
{
    DL_ASSERT(kind != CollisionShape::WorldBoundary, "castShape: a world boundary can't move");
    PhysicsHit best;
    const Vector2 e = CollisionObject2D::boundsHalf(shape, kind);
    for (CollisionObject2D *o = first_; o; o = o->next_)
    {
        if (o == exclude || o == alsoExclude || !(mask & o->layer))
            continue;
        if (passRiders && o->rides_ && static_cast<const CharacterBody2D *>(o)->floor_ == exclude)
            continue;
        if (!((bodies && o->is<PhysicsBody2D>()) || (areas && o->is<Area2D>())))
            continue;
        if (!mayReach(shape.centre, motion, e, o->world_, o->shape))
            continue;
        CastHit hit;
        if (!castAgainst(shape.centre, motion, o->world_, o->shape, &shape, kind, hit, StartInside::Block))
            continue;
        if (!best || hit.t < best.t)
            best = {o, {}, hit.t, shape.centre + motion * hit.t, hit.normal};
    }
    castAgainstTiles(shape.centre, motion, e, &shape, kind, mask, bodies, areas, StartInside::Block, best);
    return best;
}

// --- Moving platforms ------------------------------------------------------------------------

namespace {

constexpr fx12 CRUSH_DEPTH = 0.25; // px into what pushes it: well past the casts' rounding

WorldShape shifted(WorldShape w, Vector2 by)
{
    w.centre += by;
    for (int i = 0; i < w.pointCount; i++)
        w.points[i] += by;
    return w;
}

bool withinCarry(Vector2 motion)
{
    return abs(motion.x) <= PhysicsServer::MAX_CARRY && abs(motion.y) <= PhysicsServer::MAX_CARRY;
}

} // namespace

// A static body that moved this frame: where its centre was, and its turn since as the "up" vectors of the
// two frames. Their quotient is the turn whatever their rounded lengths, so over many frames the errors
// cancel; a cosine and sine rounded each frame would draw a rider towards the pivot.
struct PhysicsServer::MovedBody
{
    const MovedBody *next;
    const StaticBody2D *body; // world_ is this frame's already
    Vector2 centre, up;

    bool turned() const { return up != body->world_.up; }

    // How far the body's point that was at `p` moved.
    Vector2 motionAt(Vector2 p) const
    {
        const Vector2 to = body->world_.centre;
        if (!turned())
            return to - centre;
        const Vector2 d = p - centre;
        const Vector2 r = turn(d);
        return to + r - p;
    }
    Vector2 turn(Vector2 v) const
    {
        const Vector2 now = body->world_.up;
        const int64_t ux = up.x.raw(), uy = up.y.raw(), nx = now.x.raw(), ny = now.y.raw();
        const int64_t cosine = ux * nx + uy * ny, sine = ux * ny - uy * nx, length = ux * ux + uy * uy;
        if (length == 0)
            return v; // scaled to nothing
        auto nearest = [&](int64_t a) { return fx12::fromRaw(int32_t((a + (a < 0 ? -length : length) / 2) / length)); };
        return {nearest(v.x.raw() * cosine - v.y.raw() * sine), nearest(v.x.raw() * sine + v.y.raw() * cosine)};
    }
};

void PhysicsServer::carryCharacters(BumpAllocator &scratch)
{
    if (characterCount_ == 0)
        return;

    // Every moved body first, so that the characters are tested against this frame's places only.
    const size_t mark = scratch.used();
    const MovedBody *moved = nullptr;
    for (CollisionObject2D *o = first_; o; o = o->next_)
    {
        if (o->rides_)
            static_cast<CharacterBody2D *>(o)->unsettled_ = true;
        if (o->detects_ || o->rides_)
            continue;
        const Transform2D &global = o->globalTransform();
        const bool upright = global.b == 0 && global.c == 0 && global.d > 0 && o->world_.up == Vector2{0, -1};
        if (upright && global.origin == o->world_.centre)
            continue; // most bodies
        const StaticBody2D *body = o->as<StaticBody2D>();
        if (!body)
            continue;
        const Vector2 centre = o->world_.centre, up = o->world_.up;
        o->world_ = o->computeWorldShape();
        if (o->world_.centre != centre || o->world_.up != up)
            moved = scratch.make<MovedBody>(MovedBody{moved, body, centre, up});
    }

    for (CollisionObject2D *o = first_; o; o = o->next_)
        if (o->rides_)
            settle(static_cast<CharacterBody2D &>(*o), moved);
    scratch.rewind(mark);
}

void PhysicsServer::settle(CharacterBody2D &c, const MovedBody *moved)
{
    if (!c.unsettled_)
        return;
    c.unsettled_ = false;
    // From the bottom of a stack up, so that the top one follows a lift in the same frame.
    CharacterBody2D *crate = c.floor_ && c.floor_->rides_
                                 ? static_cast<CharacterBody2D *>(const_cast<PhysicsBody2D *>(c.floor_))
                                 : nullptr;
    if (crate)
        settle(*crate, moved);
    if (!pausing::runs(c))
    {
        c.floorAt_ = crate ? crate->world_.centre : Vector2{};
        return;
    }
    const bool slid = c.slid_;
    c.slid_ = c.crushed_ = false;

    // Moved since its own last move: by its parent, or put elsewhere by the game.
    Vector2 before = c.world_.centre;
    if (c.globalTransform().origin != before)
        c.world_ = c.computeWorldShape();
    const Vector2 drift = c.world_.centre - before;
    if (!withinCarry(drift))
        before = c.world_.centre;

    const Vector2 start = c.position;
    const MovedBody *floor = nullptr;
    if (slid && c.onFloor_ && crate && drift == Vector2{})
    {
        const Vector2 motion = c.followed_ + follow(c);
        c.platformVelocity_ = withinCarry(motion) ? motion : Vector2{};
    }
    else if (slid && c.onFloor_)
    {
        for (const MovedBody *m = moved; m && c.floor_; m = m->next)
            if (m->body == c.floor_)
                floor = m;
        const Vector2 feet = before - c.floorNormal_ * CollisionObject2D::extentAlong(c.world_, c.shape, -c.floorNormal_);
        const Vector2 motion = floor ? floor->motionAt(feet) : Vector2{};
        c.platformVelocity_ = withinCarry(motion) ? motion : Vector2{};
        // A character that something else moved this frame isn't carried: its parent is the platform or
        // moves with it, or the game put it somewhere.
        if (c.platformVelocity_ == Vector2{} || drift != Vector2{})
            floor = nullptr;
        else
            carry(c, *floor);
    }
    if (crate)
        c.floorAt_ = crate->world_.centre; // whatever wasn't followed now never is
    c.followed_ = {};
    for (const MovedBody *m = moved; m; m = m->next)
        if (m != floor && (c.mask & m->body->layer))
            push(c, before, *m);
    if (c.position != start)
        c.tree()->propagateFrom(c);
}

// Moves a character with the one it stands on, by how far that went since it last did. Returns how far.
Vector2 PhysicsServer::follow(CharacterBody2D &c)
{
    if (!c.floor_ || !c.floor_->rides_)
        return {};
    const Vector2 motion = c.floor_->world_.centre - c.floorAt_;
    c.floorAt_ = c.floor_->world_.centre;
    if (motion == Vector2{} || !withinCarry(motion))
        return {};
    c.world_ = c.computeWorldShape(); // its script may have moved it since
    if (shove(c, motion, *c.floor_) != motion && isInside(c, *c.floor_, c.floorNormal_))
        c.crushed_ = true;
    return motion;
}

void PhysicsServer::carry(CharacterBody2D &rider, const MovedBody &floor)
{
    const Vector2 motion = rider.platformVelocity_;
    Vector2 done = shove(rider, motion, *floor.body);
    bool blocked = done != motion;
    if (floor.turned())
    {
        // The feet aren't quite the point that touches (a box's corner does): set the rider down on the
        // surface again, or it sinks in a little every frame.
        constexpr int REACH = 2;
        const Vector2 normal = floor.turn(rider.floorNormal_);
        const Vector2 down = normal * -(2 * REACH);
        const WorldShape above = shifted(rider.world_, normal * REACH);
        CastHit hit;
        if (castAgainst(above.centre, down, floor.body->world_, floor.body->shape, &above, rider.shape, hit,
                        StartInside::Block))
        {
            const Vector2 onto = above.centre + down.scaledTowardZero(hit.t) - rider.world_.centre;
            done = shove(rider, onto, *floor.body);
            blocked = blocked || done != onto;
            rider.floorNormal_ = hit.normal;
        }
    }
    if (blocked && isInside(rider, *floor.body, rider.floorNormal_))
        rider.crushed_ = true;
}

void PhysicsServer::push(CharacterBody2D &character, Vector2 before, const MovedBody &mover)
{
    // As the mover sees it, it stays put and the character moves: from where the mover's motion would have
    // taken it, to where it is.
    // Too far apart for any motion within MAX_CARRY: most pairs, before the turn's 64-bit divisions.
    if (mover.body->shape != CollisionShape::WorldBoundary)
    {
        const Vector2 apart = character.world_.centre - mover.body->world_.centre;
        const Vector2 reach = CollisionObject2D::boundsHalf(character.world_, character.shape) +
                              CollisionObject2D::boundsHalf(mover.body->world_, mover.body->shape) +
                              Vector2{2 * MAX_CARRY, 2 * MAX_CARRY}; // the mover's motion, and the character's since `before`
        if (abs(apart.x) > reach.x || abs(apart.y) > reach.y)
            return;
    }
    const Vector2 motion = mover.motionAt(before);
    if (!withinCarry(motion))
        return;
    const WorldShape from = shifted(character.world_, before + motion - character.world_.centre);
    const Vector2 path = character.world_.centre - from.centre;
    const StaticBody2D &body = *mover.body;
    if (path == Vector2{} ||
        !mayReach(from.centre, path, CollisionObject2D::boundsHalf(from, character.shape), body.world_, body.shape))
        return;
    CastHit hit;
    if (!castAgainst(from.centre, path, body.world_, body.shape, &from, character.shape, hit, StartInside::Block))
        return;
    const fx12 depth = (path.scaledTowardZero(hit.t) - path).dot(hit.normal);
    if (depth <= 0)
        return;
    const Vector2 out = hit.normal * depth;
    if (shove(character, out, body) != out && isInside(character, body, hit.normal))
        character.crushed_ = true;
}

// Moves `character` by `motion`, sliding along what is in the way. Returns how far it went.
Vector2 PhysicsServer::shove(CharacterBody2D &character, Vector2 motion, const CollisionObject2D &mover)
{
    constexpr int MOVES = 3;
    Vector2 done;
    for (int i = 0; i < MOVES && motion != Vector2{}; i++)
    {
        const PhysicsHit hit = castShape(character.world_, character.shape, motion, character.mask, &character, true,
                                         false, &mover, /*passRiders=*/true);
        const Vector2 travel = hit ? motion.scaledTowardZero(hit.t) : motion;
        if (travel != Vector2{})
            character.moveBy(travel);
        done += travel;
        if (!hit)
            break;
        motion = (motion - travel).slide(hit.normal);
    }
    return done;
}

bool PhysicsServer::isInside(const CharacterBody2D &character, const CollisionObject2D &mover, Vector2 normal)
{
    // From outside, back to where it is: the part not reached is the depth.
    constexpr int REACH = MAX_CARRY;
    const WorldShape from = shifted(character.world_, normal * REACH);
    const Vector2 back = normal * -REACH;
    CastHit hit;
    return castAgainst(from.centre, back, mover.world_, mover.shape, &from, character.shape, hit, StartInside::Block) &&
           (fx12(1) - hit.t) * REACH > CRUSH_DEPTH;
}

// --- What overlaps a circle, a box or a point ------------------------------------------------

template <class T>
int PhysicsServer::overlapping(const WorldShape &shape, CollisionShape kind, int mask, T **out, int capacity) const
{
    int count = 0;
    const Vector2 half = CollisionObject2D::boundsHalf(shape, kind);
    for (CollisionObject2D *o = first_; o; o = o->next_)
    {
        if (!(mask & o->layer) || !mayReach(shape.centre, {}, half, o->world_, o->shape))
            continue;
        T *found = o->as<T>();
        if (!found || !CollisionObject2D::test(o->world_, o->shape, shape, kind))
            continue;
        if (count < capacity)
            out[count] = found;
        count++;
    }
    return count;
}

template <class T>
int PhysicsServer::atPoint(Vector2 point, int mask, T **out, int capacity) const
{
    int count = 0;
    WorldShape w;
    w.centre = point;
    for (CollisionObject2D *o = first_; o; o = o->next_)
    {
        if (!(mask & o->layer) || !mayReach(point, {}, {}, o->world_, o->shape))
            continue;
        T *found = o->as<T>();
        // test() with a shape of no size: against an outline a circle is one point, and against a
        // circle or an unturned rectangle a rectangle of no size is.
        const CollisionShape kind = o->world_.pointCount ? CollisionShape::Circle : CollisionShape::Rect;
        if (!found || !CollisionObject2D::test(o->world_, o->shape, w, kind))
            continue;
        if (count < capacity)
            out[count] = found;
        count++;
    }
    return count;
}

namespace {

// A shape of no size overlaps nothing, as touching doesn't count.
bool circleShape(Vector2 centre, fx12 radius, WorldShape &w)
{
    w.centre = centre;
    w.radius = radius;
    return radius > 0;
}
bool boxShape(Vector2 centre, Vector2 halfSize, WorldShape &w)
{
    w.centre = centre;
    w.half = halfSize;
    return halfSize.x > 0 && halfSize.y > 0;
}

} // namespace

int PhysicsServer::bodiesInCircle(Vector2 centre, fx12 radius, int mask, PhysicsBody2D **out, int capacity) const
{
    WorldShape w;
    return circleShape(centre, radius, w) ? overlapping(w, CollisionShape::Circle, mask, out, capacity) : 0;
}

int PhysicsServer::areasInCircle(Vector2 centre, fx12 radius, int mask, Area2D **out, int capacity) const
{
    WorldShape w;
    return circleShape(centre, radius, w) ? overlapping(w, CollisionShape::Circle, mask, out, capacity) : 0;
}

int PhysicsServer::bodiesInBox(Vector2 centre, Vector2 halfSize, int mask, PhysicsBody2D **out, int capacity) const
{
    WorldShape w;
    return boxShape(centre, halfSize, w) ? overlapping(w, CollisionShape::Rect, mask, out, capacity) : 0;
}

int PhysicsServer::areasInBox(Vector2 centre, Vector2 halfSize, int mask, Area2D **out, int capacity) const
{
    WorldShape w;
    return boxShape(centre, halfSize, w) ? overlapping(w, CollisionShape::Rect, mask, out, capacity) : 0;
}

int PhysicsServer::bodiesAtPoint(Vector2 point, int mask, PhysicsBody2D **out, int capacity) const
{
    return atPoint(point, mask, out, capacity);
}

int PhysicsServer::areasAtPoint(Vector2 point, int mask, Area2D **out, int capacity) const
{
    return atPoint(point, mask, out, capacity);
}
