// PhysicsServer: every CollisionObject2D in the tree (nodes/2d/physics/area2d.h), and what
// can be asked of them (Godot's PhysicsServer2D and its space queries, without
// RIDs: one thread, one backend, nodes in pools). Walkthroughs:
// docs/learning/spawning-signals-collision.html, section 4; docs/learning/physics.html.
//
// The overlap pass, once per frame after propagate(): every detecting object
// (Area2D) against every other whose bounding box reaches it on x (sort and sweep:
// the objects stay in a second list by left edge, re-sorted each frame by insertion,
// cheap since things move little between frames); it keeps the overlapping pairs and emits the
// difference to last frame: pairs that ended (areaExited / bodyExited), then pairs
// that began (areaEntered / bodyEntered). When an object leaves the tree, the
// objects that detected it are told at once. Order is deterministic (by when
// objects entered the tree), so it is the same on the DS and the PC.
//
// Areas are also told about tiles whose shape is marked `area` (tilesEntered,
// tilesExited), once per layer: one signal per cell would be dozens a frame for a wide
// area over water. Only areas with one of the two signals connected are looked at.
//
// Moving platforms (carryCharacters, at the end of SceneTree::propagate(), before the cameras and the
// overlap pass, so all of them see a rider where it is drawn): each StaticBody2D whose place or angle
// differs from the shape the last frame left carries the characters standing on it and pushes those in
// its way. site/internals/physics.md, "Moving platforms". A character with a weight carries those standing on it
// too (follow), and moveAndSlide() pushes it ("Pushing").
//
// Queries, at any time (process() included): raycast, castShape (a shape
// moving in a straight line: what CharacterBody2D::moveAndCollide uses), and what
// overlaps a circle, a box or a point (bodiesInCircle and the rest). They see
// every object where the last overlap pass left it, except characters moved by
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

class Area2D;
class BumpAllocator;
class CharacterBody2D;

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

/// @page PhysicsServer
/// A scene's 2D bodies and areas, and questions about them: `tree()->physics()`.
///
/// `bodiesInCircle()`, `bodiesInBox()`, and `bodiesAtPoint()` find the bodies at a place, and the `areas...`
/// functions find the areas: the enemies an explosion reaches, what the stylus touched, whether a spot is
/// free. An explosion:
///
///     PhysicsBody2D *hit[16];
///     const int count = std::min(tree()->physics().bodiesInCircle(centre, 40, ENEMIES, hit, 16), 16);
///     for (int i = 0; i < count; i++)
///         if (Slime *slime = hit[i]->as<Slime>())
///             slime->queueFree();
///
/// Each writes what it finds to an array, in the order the objects entered the scene, and returns how many
/// there are in all, which may be more than the array holds. `mask` picks the physics layers (bits). Touching
/// an edge doesn't count as overlapping. Tiles aren't bodies: read those with a `TileMapLayer`'s `cellTile()`
/// or a cast.
///
/// Every question sees objects where the last physics pass left them, at the end of the frame before.
/// Something moved by its `position` in this frame's `process()` is still found where it was; a `CharacterBody2D`
/// moved by `moveAndCollide()` or `moveAndSlide()` is found where it is now.
///
/// For the first thing along a line, use a `RayCast2D`, or a `ShapeCast2D` for a wide one.
class PhysicsServer
{
public:
    /// The bodies on a layer in `mask` that overlap a circle, in world pixels.
    int bodiesInCircle(Vector2 centre, fx12 radius, int mask, PhysicsBody2D **out, int capacity) const;
    /// The areas on a layer in `mask` that overlap a circle, in world pixels.
    int areasInCircle(Vector2 centre, fx12 radius, int mask, Area2D **out, int capacity) const;
    /// The bodies on a layer in `mask` that overlap an upright box reaching `halfSize` from `centre` each
    /// way, in world pixels.
    int bodiesInBox(Vector2 centre, Vector2 halfSize, int mask, PhysicsBody2D **out, int capacity) const;
    /// The areas on a layer in `mask` that overlap an upright box reaching `halfSize` from `centre` each
    /// way, in world pixels.
    int areasInBox(Vector2 centre, Vector2 halfSize, int mask, Area2D **out, int capacity) const;
    /// The bodies on a layer in `mask` whose shape contains a point, in world pixels.
    int bodiesAtPoint(Vector2 point, int mask, PhysicsBody2D **out, int capacity) const;
    /// The areas on a layer in `mask` whose shape contains a point, in world pixels.
    int areasAtPoint(Vector2 point, int mask, Area2D **out, int capacity) const;

    // The nearest hit along the ray (the earliest registered on a tie).
    PhysicsHit raycast(const RayQuery &query) const;
    // `shape` moving by `motion` (world pixels, under 512 px a step), against the
    // bodies on `mask` (and areas, with the tiles marked `area`, if asked): the first contact. Touching or overlapping a body only stops
    // a motion that goes further into it, so a body can slide along or leave one. `passRiders`: not against
    // the characters standing on `exclude`.
    PhysicsHit castShape(const CollisionObject2D::WorldShape &shape, CollisionShape kind, Vector2 motion, int mask,
                         const CollisionObject2D *exclude, bool bodies = true, bool areas = false,
                         const CollisionObject2D *alsoExclude = nullptr, bool passRiders = false) const;

    // The cells of `layer` whose area shapes `area` touches (Area2D::tilesTouched).
    int areaTilesTouched(const Area2D &area, const TileMapLayer &layer, MapCell *out, int capacity) const;

    static constexpr int MAX_TILE_LAYERS = DL_TILE_LAYERS;
    void addTileLayer(TileMapLayer &layer);
    void removeTileLayer(TileMapLayer &layer);
    int tileLayerCount() const { return tileLayerCount_; }
    const TileMapLayer *tileLayer(int i) const { return tileLayers_[i]; }

    // Every tile collision shape of `layer` in cells overlapping the world box from
    // `lo` of size `size` (in pixels): f(points, count, radius, area). (The PC host's F2.)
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
                    f(w.points, w.count, w.radius, shapes[k].area);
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
    // Moves characters with the static bodies that moved this frame. `scratch` is given back.
    void carryCharacters(BumpAllocator &scratch);
    static constexpr int MAX_CARRY = 16; // px a frame on x or y; more is a jump to a new place

    // Counts overlap passes (frames): a RayCast2D keeps its answer for one.
    uint32_t step() const { return step_; }

    const CollisionObject2D *first() const { return first_; }
    int overlapCount() const { return count_; }
    bool isOverlapping(const CollisionObject2D &object) const; // in any current pair, either side, or on tiles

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

    // Does the pass look at `layer`'s area shapes for `area`?
    static bool detectsTiles(const Area2D &area, const TileMapLayer &layer);
    static bool touchesAreaTile(const Area2D &area, const TileMapLayer &layer, MapCell cell);
    static bool touchesTiles(const Area2D &area, const TileMapLayer &layer, bool before);
    bool findTouchedTiles(); // whether some area has something to be told
    void tellTouchedTiles(bool entered);
    int tileLayerIndex(const TileMapLayer &layer) const; // in tileLayers_, or -1
    // The Ts (bodies or areas) on `mask` overlapping `shape`.
    template <class T>
    int overlapping(const CollisionObject2D::WorldShape &shape, CollisionShape kind, int mask, T **out,
                    int capacity) const;
    template <class T> int atPoint(Vector2 point, int mask, T **out, int capacity) const;

    friend class CharacterBody2D; // follow
    struct MovedBody;
    void settle(CharacterBody2D &character, const MovedBody *moved);
    Vector2 follow(CharacterBody2D &character);
    void carry(CharacterBody2D &rider, const MovedBody &floor);
    void push(CharacterBody2D &character, Vector2 before, const MovedBody &mover);
    Vector2 shove(CharacterBody2D &character, Vector2 motion, const CollisionObject2D &mover);
    static bool isInside(const CharacterBody2D &character, const CollisionObject2D &mover, Vector2 normal);

    CollisionObject2D *first_ = nullptr, *last_ = nullptr;
    int characterCount_ = 0;       // CharacterBody2Ds among them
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
                    CollisionShape moverKind, int mask, bool solid, bool areas, StartInside start,
                    PhysicsHit &best) const;
};
