// PhysicsServer3D: every CollisionObject3D in the tree (nodes/3d/physics/collision_object3d.h), and
// what can be asked of them; the 3D counterpart of PhysicsServer (physics_server.h), with the same
// rules. The overlap pass, once per frame after propagate(), tells areas what began and ended
// overlapping them (in registration order, so the same on the DS and the PC). Queries, at any time:
// raycast and castShape (a sphere or capsule moving in a straight line: what moveAndCollide uses).
// They see every object where the last pass left it, except bodies moved since by moveAndCollide.
// Only PhysicsBody3Ds block a moving shape; a ray hits them, and areas if asked.
//
// Moving platforms (carryCharacters): PhysicsServer's rules, with CharacterBody3D's push-out in place of the
// casts (site/internals/physics.md, "Moving platforms").

#pragma once

#include "duality/nodes/3d/physics/collision_object3d.h"

#include "duality/core/memory/engine_limits.h" // DL_OVERLAPS, DL_NEAR_PIECES

#include <cstdint>

class Area3D;
class BumpAllocator;
class CharacterBody3D;
class PhysicsBody3D;

// What a query hit. `collider` is valid until the end of the frame.
struct PhysicsHit3D
{
    CollisionObject3D *collider = nullptr;
    fx12 t;         // the fraction of the ray or motion before contact (0..1)
    Vector3 point;  // ray: where it touched; castShape: the moving shape's centre then
    Vector3 normal; // the surface's outward unit normal there
    explicit operator bool() const { return collider != nullptr; }
};

struct RayQuery3D
{
    Vector3 from, to;                            // under 64 m apart
    int mask = 1;                                // layers it hits
    bool bodies = true, areas = false;           // what kinds it hits
    bool hitFromInside = false;                  // starting inside: hit at t = 0 (unless heading out)
    const CollisionObject3D *exclude = nullptr;  // e.g. the caster itself
};

/// @page PhysicsServer3D
/// A scene's 3D bodies and areas, and questions about them: `tree()->physics3d()`.
///
/// `bodiesInSphere()` finds the bodies around a place and `areasInSphere()` the areas: the enemies a blast
/// reaches, the switches near the player.
///
///     PhysicsBody3D *hit[16];
///     const int count = std::min(tree()->physics3d().bodiesInSphere(centre, 3, ENEMIES, hit, 16), 16);
///
/// Each writes what it finds to an array, in the order the objects entered the scene, and returns how many
/// there are in all, which may be more than the array holds. `mask` picks the physics layers (bits). Touching
/// an edge doesn't count as overlapping.
///
/// Every question sees objects where the last physics pass left them, at the end of the frame before.
/// Something moved by its `position` in this frame's `process()` is still found where it was; a body moved by
/// `moveAndCollide()` or `moveAndSlide()` is found where it is now.
///
/// For the first thing along a line, use a `RayCast3D`.
class PhysicsServer3D
{
public:
    /// The bodies on a layer in `mask` that overlap a sphere, in world metres; `radius` under 4 with the
    /// other shape's own.
    int bodiesInSphere(Vector3 centre, fx12 radius, int mask, PhysicsBody3D **out, int capacity) const;
    /// The areas on a layer in `mask` that overlap a sphere, in world metres; `radius` under 4 with the
    /// other shape's own.
    int areasInSphere(Vector3 centre, fx12 radius, int mask, Area3D **out, int capacity) const;

    // The nearest hit along the ray (the earliest registered on a tie).
    PhysicsHit3D raycast(const RayQuery3D &query) const;
    // A Sphere or Capsule `shape` moving by `motion` (world metres, under 64) against the bodies on
    // `mask`: the first contact. Touching or overlapping a body only stops a motion that goes further
    // into it, so a body can slide along or leave one.
    PhysicsHit3D castShape(const CollisionObject3D::WorldShape &shape, CollisionShape3D kind, Vector3 motion, int mask,
                           const CollisionObject3D *exclude) const;

    // The bodies on `mask` (not `exclude`) whose bounds reach the world box lo..hi, a Mesh body's
    // triangles under the box each as a piece: writes them to out, returns how many; panics past
    // `capacity` (at most DL_NEAR_PIECES).
    int piecesNear(Vector3 lo, Vector3 hi, int mask, const CollisionObject3D *exclude, NearPiece *out,
                   int capacity) const;
    // The same for one body, whatever its layer.
    static int piecesOf(CollisionObject3D &object, Vector3 lo, Vector3 hi, NearPiece *out, int capacity);

    void add(CollisionObject3D &object);
    // Tells the objects that detected it (unless `notify` is false: the object is being destroyed).
    void remove(CollisionObject3D &object, bool notify = true);
    void update(); // the per-frame pass
    // Moves characters with the static bodies that moved this frame. `scratch` is given back.
    void carryCharacters(BumpAllocator &scratch);
    static constexpr int MAX_CARRY = 1; // metres a frame on x, y or z; more is a jump to a new place

    // Counts overlap passes (frames): a RayCast3D keeps its answer for one.
    uint32_t step() const { return step_; }

    const CollisionObject3D *first() const { return first_; }
    int overlapCount() const { return count_; }
    bool isOverlapping(const CollisionObject3D &object) const; // in any current pair, either side

private:
    template <class T>
    int inSphere(Vector3 centre, fx12 radius, int mask, T **out, int capacity) const;

    struct OverlapPair
    {
        CollisionObject3D *detector; // the area that reports the overlap
        CollisionObject3D *detected; // what it overlaps
    };
    static bool before(const OverlapPair &x, const OverlapPair &y); // order by registration
    int find(const OverlapPair &p) const;                           // index in pairs_, or -1
    void insert(const OverlapPair &p);
    void erase(int index);
    static void emit(const OverlapPair &p, bool entered);

    struct MovedBody;
    static void push(CharacterBody3D &character, Vector3 before, const MovedBody &mover);

    CollisionObject3D *first_ = nullptr, *last_ = nullptr;
    int characterCount_ = 0; // CharacterBody3Ds among them
    uint32_t nextSerial_ = 0;
    OverlapPair pairs_[DL_OVERLAPS]; // current overlaps, sorted by registration order
    int count_ = 0;
    uint32_t step_ = 0;
    OverlapPair scratch_[DL_OVERLAPS], began_[DL_OVERLAPS], ended_[DL_OVERLAPS]; // used inside update()
};
