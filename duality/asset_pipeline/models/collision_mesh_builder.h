// The PC side of collision meshes (3D-19): triangles from a model -> a CollisionMesh's data
// (core/math/geometry/collision_mesh.h): long triangles split, vertices in fx12 and shared, the X/Z grid
// of cells listing triangles. The model converter calls it for nodes named "...-col" / "...-colonly";
// the generated models.cpp holds the result, and the editor views it in memory (collisionMeshView).

#pragma once

#include "duality/core/math/geometry/collision_mesh.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

struct ConvertedCollisionMesh
{
    std::string name; // "level/Ground"
    std::vector<Vector3> vertices;
    std::vector<uint16_t> triangles; // three indices each
    AABB bounds;
    fx12 gridX, gridZ;
    int cellShift = CollisionMesh::MIN_CELL_SHIFT;
    int columns = 0, rows = 0;
    std::vector<uint32_t> cellStarts; // columns * rows + 1
    std::vector<uint16_t> cellTriangles;
    std::vector<TrianglePlane> planes; // one per triangle, from the fx12 corners

    int triangleCount() const { return int(triangles.size() / 3); }
    int bytes() const; // what it costs the ROM
};

// Triangles (three corners each, in the mesh's metres) -> a collision mesh named `name`. Triangles with
// an edge over CollisionMesh::MAX_TRIANGLE_EDGE are halved until none has; slivers (under 1 mm^2) are
// dropped. The cell size is the smallest power of two from 0.5 to 8 m at which the cells holding
// anything list about 8 triangles on average (fewer cells for a sparse mesh). False with `error` set
// if the mesh is empty or too large (65535 vertices or triangles, 65536 cells).
bool buildCollisionMesh(const std::string &name, const std::vector<std::array<double, 3>> &corners,
                        ConvertedCollisionMesh &out, std::string &error);

// The body the build's density check assumes walks on a mesh: an upright capsule, as a CharacterBody3D
// (a model's "collisionBody" import setting). In metres; `move` is the most it moves in a frame.
struct CollisionBodySize
{
    double radius = 0.3, height = 1.8, move = 0.1, floorSnapLength = 0.1;
};

// The place, anywhere over the mesh, where such a body would be handed the most triangles, and how many.
// The engine hands a moving body every triangle whose box meets the box round its move (CharacterBody3D's
// query: the capsule grown by its radius and floor snap; trianglesNear) and panics past DL_NEAR_PIECES.
// Body centres are sampled every 10 cm across, and each box is grown by half that, so the count errs high,
// never low; up and down it is exact.
struct BusiestBodyPlace
{
    int triangles = 0;
    std::array<double, 3> centre{}; // the body's centre, in the mesh's metres
};
BusiestBodyPlace mostTrianglesNearABody(const ConvertedCollisionMesh &mesh, const CollisionBodySize &body);

// The runtime form, pointing into `c` (valid while `c` lives and is unchanged).
CollisionMesh collisionMeshView(const ConvertedCollisionMesh &c);

// The generated C++ for one mesh: its arrays, its CollisionMesh and its CollisionMeshEntry, with names
// ending in `id` (inside the generated file's unnamed namespace).
std::string collisionMeshToCpp(const ConvertedCollisionMesh &c, const std::string &id);
