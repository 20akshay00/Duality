// CollisionMesh: a model's triangles for collision (3D-19), and the queries against them. Made by the
// model converter from a glTF node named "...-col" or "...-colonly" (asset_pipeline/models/
// collision_mesh_builder.h) and kept in the ROM; a StaticBody3D with shape Mesh uses one.
//
// A level has thousands of triangles; a query tests only those near its path. The converter lays an
// X/Z grid of square cells over the mesh (seen from above, y ignored) and lists, per cell, every
// triangle whose bounds cross it. A query takes its path's box into the mesh's space, visits the
// cells under it and casts against each listed triangle (rounded_core.h: a triangle is a two-sided
// core of 3 corners, radius 0). A triangle listed in several cells is tested once per cell: the
// answer is the same, only slower.
//
// Units: the mesh's own metres in fx12, placed in the world by its body's transform (turned, moved,
// scaled). The converter splits triangles longer than MAX_TRIANGLE_EDGE, so every triangle a query
// meets lies within rounded_core's MAX_CORE_REACH of it.

#pragma once

#include "duality/core/math/geometry/aabb.h"
#include "duality/core/math/geometry/rounded_core.h"
#include "duality/core/math/geometry/segment_push_out.h"
#include "duality/core/math/linalg/transform3d.h"

#include <cstdint>

// A triangle's plane, worked out by the converter so the DS never takes its square root: the unit normal
// (following the corners' winding) and n . x = offset for x on it, in the mesh's metres.
struct TrianglePlane
{
    Vector3 normal;
    fx12 offset;
};

struct CollisionMesh
{
    static constexpr int MIN_CELL_SHIFT = 11, MAX_CELL_SHIFT = 15; // cells 0.5 to 8 m (raw fx12 units)
    static constexpr int MAX_TRIANGLE_EDGE = 16;                    // m: longer edges are split

    const char *name;
    uint32_t id;                    // core::hashName(name)
    const Vector3 *vertices;        // the mesh's metres
    int vertexCount;
    const uint16_t (*triangles)[3]; // indices into vertices
    int triangleCount;
    AABB bounds;                    // every vertex

    // The grid, over x and z: cell (column c, row r) covers x from gridX + c * side and z from
    // gridZ + r * side, side = 2^cellShift raw units. Its triangles are cellTriangles[cellStarts[i]]
    // to cellTriangles[cellStarts[i + 1] - 1], i = r * columns + c.
    fx12 gridX, gridZ;
    int cellShift;
    int columns, rows;
    const uint32_t *cellStarts; // columns * rows + 1
    const uint16_t *cellTriangles;
    const TrianglePlane *planes = nullptr; // one per triangle (push-out needs them)

    // A registered mesh (CollisionMeshEntry) by name; nullptr if there's none.
    static const CollisionMesh *find(uint32_t id);
    static const CollisionMesh *find(const char *name);
    // Every registered mesh, for the tools' lists.
    static int count();
    static const CollisionMesh &at(int index);
};

// A converted collision mesh's entry: the generated models.cpp makes one per mesh (the editor one per
// mesh it converts at run time). It joins the list CollisionMesh::find searches while it lives.
class CollisionMeshEntry
{
public:
    explicit CollisionMeshEntry(const CollisionMesh &mesh);
    CollisionMeshEntry(const CollisionMeshEntry &) = delete;
    CollisionMeshEntry &operator=(const CollisionMeshEntry &) = delete;
    ~CollisionMeshEntry();

    const CollisionMesh &mesh() const { return *mesh_; }
    CollisionMeshEntry *next() const { return next_; }

private:
    const CollisionMesh *mesh_;
    CollisionMeshEntry *next_ = nullptr;
};

// A point (`segment` false) or the segment centre +- halfAxis, moving by `motion` (world metres),
// against the mesh placed in the world by `place`, grown by `radius`: the earliest contact, as
// castPointCore / castSegmentCore. `placeInverse` is place.affineInverse(), which the caller keeps.
bool castMesh(const CollisionMesh &mesh, const Transform3D &place, const Transform3D &placeInverse, Vector3 centre,
              Vector3 halfAxis, bool segment, Vector3 motion, fx12 radius, CastHit3D &hit,
              StartInside start = StartInside::Block);

// The triangles under the world box from lo to hi, each once (`placeInverse`: world -> the mesh's metres,
// the inverse of its placing): writes their indices to out and returns how many; panics past `capacity`.
int trianglesNear(const CollisionMesh &mesh, const Transform3D &placeInverse, Vector3 lo, Vector3 hi, uint16_t *out,
                  int capacity);

// The segment a-b grown by `radius`, in the mesh's own metres, against its triangle t (segment_push_out.h).
bool pushOutOfMeshTriangle(const CollisionMesh &mesh, int t, Vector3 a, Vector3 b, fx12 radius, PushOut &out);

// Is the point a (a == b) or the segment from a to b closer than `radius` to the placed mesh?
// Touching doesn't count. `placeInverse` is place.affineInverse(); `placeScale` the placing's scale when
// it is the same along x, y and z (triangles far from their stored planes are skipped), else 0.
bool meshNear(const CollisionMesh &mesh, const Transform3D &place, const Transform3D &placeInverse, fx12 placeScale,
              Vector3 a, Vector3 b, fx12 radius);
