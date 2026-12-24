// PhysicsServer: every CollisionObject2D in the tree (nodes/2d/physics/area2d.h), and what
// can be asked of them (Godot's PhysicsServer2D and its space queries, without
// RIDs: one thread, one backend, nodes in pools). Walkthroughs:
// docs/learning/spawning-signals-collision.html, section 4; docs/learning/physics.html.
//
// The overlap pass, once per frame after propagate(): every detecting object
// (Area2D) against every other whose bounding box reaches it on x (sort and sweep:
// the objects stay in a second list by left edge, re-sorted each frame by insertion,
// nearly linear since things move little between frames); it keeps the overlapping pairs and emits the
// difference to last frame: pairs that ended (areaExited / bodyExited), then pairs
// that began (areaEntered / bodyEntered). When an object leaves the tree, the
// objects that detected it are told at once. Order is deterministic (by when
// objects entered the tree), so it is the same on the DS and the PC.
//
// Queries, at any time (process() included): raycast, and castShape (a shape
// moving in a straight line: what CharacterBody2D::moveAndCollide uses). They see
// every object where the last overlap pass left it, except bodies moved by
// moveAndCollide since, which are seen where they are now. Only PhysicsBody2Ds
// and tile map layers' tiles block a moving shape; a ray hits them, and areas if
// asked. One-way shapes block only motions onto their open side (area2d.h).
//
// Tile map layers (13d) are registered too: their tiles' collision shapes are tested
// only in the cells under a query's path (the cells the moving shape's bounding box
// sweeps over), so a level of thousands of tiles costs a few cells per move.

#pragma once

#include "duality/nodes/2d/canvas/tile_map_layer.h"
#include "duality/nodes/2d/physics/collision_object2d.h"

#include "duality/core/memory/engine_limits.h" // DL_OVERLAPS, DL_TILE_LAYERS

#include <cstdint>

// What a query hit. `collider` is valid until the end of the frame (a freed node
// is destroyed at the frame's end, not before).
struct PhysicsHit
{
    Node2D *collider = nullptr; // a CollisionObject2D, or a TileMapLayer
    MapCell mapCell;            // the tile's cell, when the collider is a TileMapLayer
    fx12 t;      // the fraction of the ray or motion before contact (0..1)
    Vector2 point;  // ray: where it touched; castShape: the moving shape's centre then
    Vector2 normal; // the surface's outward unit normal there
    explicit operator bool() const { return collider != nullptr; }
};

// One tile collision shape where it is in the world (a cell's tile, flipped as the
// cell is): a convex polygon grown by a radius.
struct TileShapeInWorld
{
    Vector2 points[MAX_POLYGON_POINTS];
    int count = 0;
    fx12 radius;
    bool box = false; // an axis-aligned rectangle: points 0 and 2 are opposite corners
    bool oneWay = false;
    Vector2 up;       // a one-way shape's open side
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

    static constexpr int MAX_TILE_LAYERS = DL_TILE_LAYERS;
    void addTileLayer(TileMapLayer &layer);
    void removeTileLayer(TileMapLayer &layer);
    int tileLayerCount() const { return tileLayerCount_; }
    const TileMapLayer *tileLayer(int i) const { return tileLayers_[i]; }

    // Every tile collision shape of `layer` in cells overlapping the world box from
    // `lo` of size `size` (in pixels): f(points, count, radius). (The PC host's F2.)
    template <class F>
    void forEachTileShape(const TileMapLayer &layer, Vector2 lo, Vector2 size, F f) const
    {
        int x0, y0, x1, y1;
        if (!cellRange(layer, lo, lo + size, x0, y0, x1, y1))
            return;
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++)
            {
                const TileCollisionShape *shapes;
                const int n = tileShapes(layer, {x, y}, shapes);
                for (int k = 0; k < n; k++)
                {
                    const TileShapeInWorld w = tileShapeInWorld(layer, {x, y}, shapes[k]);
                    f(w.points, w.count, w.radius);
                }
            }
    }
    // The cells of `layer` that the world box lo..hi overlaps (false: none).
    static bool cellRange(const TileMapLayer &layer, Vector2 lo, Vector2 hi, int &x0, int &y0, int &x1, int &y1);
    // A cell's collision shapes (how many; `first` is set), if the layer collides.
    static int tileShapes(const TileMapLayer &layer, MapCell cell, const TileCollisionShape *&first);
    static TileShapeInWorld tileShapeInWorld(const TileMapLayer &layer, MapCell cell, const TileCollisionShape &shape);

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
    void sortByLeftEdge(); // insertion sort of the x list
    static fx12 leftEdge(const CollisionObject2D &o);  // its bounding box's, on x
    static fx12 rightEdge(const CollisionObject2D &o);

    CollisionObject2D *first_ = nullptr, *last_ = nullptr;
    CollisionObject2D *xFirst_ = nullptr; // the objects by their bounding box's left edge
    uint32_t nextSerial_ = 0;
    OverlapPair pairs_[DL_OVERLAPS]; // current overlaps, sorted by (a, b) registration order
    int count_ = 0;
    uint32_t step_ = 0;
    OverlapPair scratch_[DL_OVERLAPS], began_[DL_OVERLAPS], ended_[DL_OVERLAPS]; // used inside update()
    TileMapLayer *tileLayers_[MAX_TILE_LAYERS] = {};
    int tileLayerCount_ = 0;

    // The tiles' nearest hit for a point (mover nullptr) or a shape moving from
    // `from` by `motion`, its bounding half size `extent`; improves `best`.
    void castAgainstTiles(Vector2 from, Vector2 motion, Vector2 extent, const CollisionObject2D::WorldShape *mover,
                    CollisionShape moverKind, int mask, StartInside start, PhysicsHit &best) const;
};
