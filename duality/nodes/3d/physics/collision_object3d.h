// CollisionObject3D: the base of everything that collides in 3D (its shape, layer and mask), as
// CollisionObject2D is in 2D; Area3D detects, PhysicsBody3D blocks. They are registered with the
// tree's PhysicsServer3D (nodes/servers/physics_server3d.h), which runs the overlap pass once per frame
// and answers queries.
//
//   Node3D
//    '- CollisionObject3D   shape, layer, mask; registered with the server
//        |- Area3D          detects: areaEntered / areaExited, bodyEntered / bodyExited
//        '- PhysicsBody3D   blocks and is blocked: moveAndCollide
//            |- StaticBody3D       floors, walls, crates
//            '- CharacterBody3D    moveAndSlide: players, enemies
//
// Shapes, centred on the node (its global transform applies), each a convex core grown by a radius
// (core/math/geometry/rounded_core.h):
//   Sphere         a point grown by `radius` (scaled by the largest scale)
//   Box            8 corners, `halfSize` each way, turned and stretched with the node
//   Capsule        a segment along the node's y grown by `radius`; `height` from end to end (Godot's)
//   WorldBoundary  the endless plane through the node across its y axis, everything below it solid
//   Mesh           a model's triangles (core/math/geometry/collision_mesh.h), each a 3-corner core
// Only spheres and capsules can move (3d-plan.md, "Made in 3D-19").

#pragma once

#include "duality/core/math/geometry/collision_mesh.h"
#include "duality/core/math/geometry/rounded_core.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/object/signal.h"

#include <cstdint>

/// The shape of a 3D collision object, centred on the node; it turns and scales with it.
enum class CollisionShape3D : uint8_t
{
    /// A ball of `radius`.
    Sphere,
    /// A box `halfSize` from the centre each way.
    Box,
    /// An upright capsule along the node's y: `radius` round, `height` from end to end.
    Capsule,
    /// An endless plane through the node, everything below it (against its y axis) solid: a floor as
    /// it is, a wall or a slope when turned.
    WorldBoundary,
    /// A model's triangles (`collisionMesh`): a level's floors and walls. Stays put; doesn't detect.
    Mesh,
};

DL_ENUM(CollisionShape3D,
        DL_ENUM_VALUE(CollisionShape3D, Sphere),
        DL_ENUM_VALUE(CollisionShape3D, Box),
        DL_ENUM_VALUE(CollisionShape3D, Capsule),
        DL_ENUM_VALUE(CollisionShape3D, WorldBoundary),
        DL_ENUM_VALUE(CollisionShape3D, Mesh))

class PhysicsServer3D;

/// The base of everything that collides in 3D: a shape, the layers it is on and the layers it detects.
///
/// A game places one of its kinds: an `Area3D` detects what overlaps it and blocks nothing, a
/// `PhysicsBody3D` (`StaticBody3D`) blocks and is blocked. Both take their shape and layers from here.
///
/// The shape is centred on the node and turns and scales with it: a sphere of `radius`, a box of
/// `halfSize`, a capsule of `radius` and `height` standing along the node's y axis, a world boundary
/// (an endless plane with everything below it solid), or a model's triangles (`collisionMesh`, made from
/// a glTF node named "...-col" or "...-colonly"). Only spheres and capsules can be moved with
/// `moveAndCollide()`; boxes, boundaries and meshes are for what stays put. A mesh blocks bodies and
/// rays and is detected by spherical and capsule areas; box areas and other meshes don't see it.
///
/// Layers are bits, named in the project's settings: `layer` says which layers the object is on, `mask`
/// which layers it detects or is blocked by. A detects B when A's `mask` shares a bit with B's `layer`.
/// `mask` starts at 0 here (an area detects nothing until it is set), and at 1 on bodies.
///
/// Units are metres. Every frame each area is tested against every other collision object, and each
/// query looks at every object: fine for the tens of objects a DS scene has. Radii (two shapes'
/// together) must stay under 4 m, and a shape's corners within 128 m of anything moving against it.
class CollisionObject3D : public Node3D
{
    DL_NODE(CollisionObject3D, Node3D)

public:
    ~CollisionObject3D() override; // destroyed while registered: unregisters, telling no one

    /// The shape's kind: Sphere, Box, Capsule, WorldBoundary or Mesh.
    /// @group Shape
    CollisionShape3D shape = CollisionShape3D::Sphere;
    /// A Mesh shape's triangles: a model's collision mesh ("level/Ground-col"); none collides with nothing.
    /// @group Shape
    /// @showIf shape Mesh
    const CollisionMesh *collisionMesh = nullptr;
    /// A sphere's or capsule's radius, in metres.
    /// @range 0 4 0.01
    /// @group Shape
    /// @showIf shape Sphere Capsule
    fx12 radius = 0.5;
    /// A box's half width, height and depth, in metres.
    /// @group Shape
    /// @showIf shape Box
    Vector3 halfSize{0.5, 0.5, 0.5};
    /// A capsule's height from end to end, in metres (at least twice the radius).
    /// @range 0 16 0.01
    /// @group Shape
    /// @showIf shape Capsule
    fx12 height = 2;
    /// The physics layers this object is on (bits; named in the project's settings).
    /// @flags layers
    /// @group Collision
    int layer = 1;
    /// The physics layers it detects or is blocked by (bits).
    /// @flags layers
    /// @group Collision
    int mask = 0;

    /// Whether this object's shape and `other`'s overlap now, whatever their layers and masks.
    ///
    /// Both must be in the tree. Touching doesn't count.
    bool overlaps(const CollisionObject3D &other) const;

    // The shape in world space, as of the last overlap pass or the object's own last move
    // (moveAndCollide, but not a StaticBody3D's), whichever came later.
    struct WorldShape
    {
        Vector3 centre;
        fx12 radius;      // Sphere, Capsule
        Vector3 halfAxis; // Capsule: centre to each end of its segment
        Vector3 up;       // WorldBoundary: the plane's normal (the node's y)
        Vector3 corners[8]; // the core: Sphere 1, Capsule 2, Box 8; Mesh: its world bounds' two corners
        const CollisionMesh *mesh = nullptr; // Mesh
        Transform3D place;                   // the node's global transform (a character's own moves don't update it)
        Transform3D placeInverse;            // Mesh: world -> the mesh's metres, for push-out
        fx12 placeScale = 1;                 // Mesh: its scale, when even (push-out needs it even)
        bool evenScale = true;               // Mesh: scaled the same along x, y and z
        Vector3 normals[6]; // Box: each face's outward normal
        uint8_t cornerCount = 0;
        const CoreTopology *topology = &POINT_TOPOLOGY;
    };
    const WorldShape &worldShape() const { return world_; }
    const CollisionObject3D *nextInWorld() const { return next_; }

    // The shape's core, for rounded_core.h (a view into `w`).
    static ConvexCore core(const WorldShape &w) { return {w.corners, w.normals, w.cornerCount, w.topology}; }
    // How far a shape reaches along the unit vector n from its centre.
    static fx12 extentAlong(const WorldShape &w, CollisionShape3D kind, Vector3 n);
    // Its half size around its centre (an axis-aligned bound); a world boundary has none.
    static Vector3 boundsHalf(const WorldShape &w, CollisionShape3D kind);
    // Do two shapes overlap (touching doesn't count)?
    static bool test(const WorldShape &a, CollisionShape3D shapeA, const WorldShape &b, CollisionShape3D shapeB);
    // Push-out (core/math/geometry/segment_push_out.h): the world segment a-b grown by `radius` against
    // the shape, or against a Mesh's triangle `triangle`; `out.point` on the shape's surface. A Mesh must
    // be scaled evenly (panics otherwise).
    static bool pushOut(const WorldShape &w, CollisionShape3D kind, int triangle, Vector3 a, Vector3 b, fx12 radius,
                        PushOut &out);
    // The same against a Mesh, in two halves: the segment taken into the mesh's metres once, then each
    // triangle near it (the world -> mesh transform costs as much as a rejected triangle).
    struct MeshSegment
    {
        Vector3 a, b;
        fx12 radius;
    };
    static MeshSegment toMeshSpace(const WorldShape &w, Vector3 a, Vector3 b, fx12 radius);
    static bool pushOutOfMesh(const WorldShape &w, int triangle, const MeshSegment &s, PushOut &out);

protected:
    void engineEnterTree() override;
    void engineExitTree() override;

    bool detects_ = false; // only detectors (Area3D) are told about overlaps
    bool rides_ = false;   // a CharacterBody3D: moving bodies carry and push it (a flag, as a destructor has lost the type)

private:
    friend class PhysicsServer3D;
    friend class PhysicsBody3D;
    WorldShape computeWorldShape() const; // where it is now (parentTransform() * localTransform())
    // world_ is computeWorldShape() for the node's transform and shape as they are: the overlap pass then
    // skips the square roots and the inverse (most objects stand still).
    bool worldShapeCurrent() const;
    void rememberWorldShapeInputs();

    // What world_ was computed from (worldShapeCurrent); stamp 0: unknown.
    struct WorldShapeInputs
    {
        uint32_t stamp = 0;
        CollisionShape3D shape = CollisionShape3D::Sphere;
        const CollisionMesh *mesh = nullptr;
        fx12 radius, height;
        Vector3 halfSize;
    };

    PhysicsServer3D *registeredIn_ = nullptr;
    CollisionObject3D *prev_ = nullptr, *next_ = nullptr; // the world's list, in registration order
    uint32_t serial_ = 0;                                  // registration order
    WorldShape world_{};
    WorldShapeInputs worldInputs_;
    Vector3 worldHalf_; // boundsHalf(world_), for the overlap pass's box test
};

// A body near a moving one, for push-out: the whole body, or one triangle of a Mesh body.
struct NearPiece
{
    CollisionObject3D *object;
    int triangle; // a Mesh's triangle; -1 for other shapes
};
