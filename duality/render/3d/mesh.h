// Mesh: a model's shape, ready for the 3D hardware (docs/learning/3d.html, sections 5f and 5j). Its
// geometry commands are packed beforehand (PackedCommandWriter) and kept in the ROM data; drawing
// it puts the node's matrix in the frame's command list and a call to these words after it
// (GeometryList::callPacked): they are sent to the hardware from where they are, not copied.
//
// A mesh is one or more surfaces, each with its own commands and material (Godot's ArrayMesh): a
// model converted from glTF has one surface per material it uses (duality/asset_pipeline/
// model_converter.h); the built-in primitives have one, without a material. A MeshInstance3D's
// materialOverride replaces every surface's material.
//
// Vertices are 1.3.12 (-8 .. 8). A bigger model is stored divided by 2^scaleShift and drawn
// with its matrix scaled back up (exact: the 3D-0 decision). The built-in primitives fit as
// they are; converted models use the shift.
//
// What a surface carries: primitives, normals, texture coordinates (Godot's 0..1, stored x 4096,
// scaled by the texture matrix: renderer_3d.h), vertex colours (converted models that have
// them) and vertices; a skinned mesh's also matrix restores (bone_pose.h).

#pragma once

#include "duality/core/math/geometry/aabb.h"

#include <cstdint>

struct MeshSurface
{
    const uint32_t *words; // packed commands: a closed block (packed_command_writer.h)
    int wordCount;
    int polygons, vertices; // what one draw adds to the frame's 2048 / 6144
    uint32_t materialId;    // core::hashName of a named material (StandardMaterial3D::find); 0: none
};

struct Mesh
{
    static constexpr int MAX_SURFACES = 8; // the converter refuses more (MeshInstance3D keeps one texture each)

    const char *name;
    uint32_t id;            // core::hashName(name)
    const MeshSurface *surfaces;
    int surfaceCount;
    int polygons, vertices; // every surface's together
    int scaleShift;         // stored vertices are the model's divided by 2^scaleShift
    AABB bounds;            // the model's box, in its own units (after scaling back)
    // Skinned (3D-14): the bones of the skeleton it was converted for (skeleton_data.h), 0 for a
    // rigid mesh. A skinned mesh's vertices are in their bones' spaces and its commands restore
    // the bones' matrix stack slots: it's drawn only under a Skeleton3D with that many bones.
    int boneCount = 0;

    // A mesh by name: the built-in primitives (BoxMesh, PlaneMesh, SphereMesh, CylinderMesh), then
    // the registered ones (MeshEntry: converted models). nullptr if there's none.
    static const Mesh *find(uint32_t id);
    static const Mesh *find(const char *name);
    // Every mesh (the built-ins first), for the tools' lists.
    static int count();
    static const Mesh &at(int index);
};

// A converted mesh's entry: the generated models.cpp makes one per mesh (and the editor and the
// tools one per mesh they convert at run time). It joins the list Mesh::find searches while it
// lives.
class MeshEntry
{
public:
    explicit MeshEntry(const Mesh &mesh);
    MeshEntry(const MeshEntry &) = delete;
    MeshEntry &operator=(const MeshEntry &) = delete;
    ~MeshEntry();

    static MeshEntry *first();
    MeshEntry *next() const { return next_; }
    const Mesh &mesh() const { return *mesh_; }

private:
    const Mesh *mesh_;
    MeshEntry *next_ = nullptr;
};
