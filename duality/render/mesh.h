// Mesh: a model's shape, ready for the 3D hardware (docs/3d.html, section 5f). Its geometry
// commands are packed beforehand (PackedCommandWriter) and kept in the ROM data; drawing it
// puts the node's matrix in the frame's command list and a call to these words after it
// (GeometryList::callPacked): they are sent to the hardware from where they are, not copied.
//
// Vertices are 1.3.12 (-8 .. 8). A bigger model is stored divided by 2^scaleShift and drawn
// with its matrix scaled back up (exact: the 3D-0 decision). The built-in primitives fit as
// they are; models converted from glTF (3D-11) use the shift.
//
// What a mesh carries: primitives, normals, texture coordinates (Godot's 0..1, stored x 4096,
// scaled by the texture matrix: renderer_3d.h) and vertices. Vertex colours come with imported
// models (3D-11).

#pragma once

#include "duality/core/math/aabb.h"

#include <cstdint>

struct Mesh
{
    const char *name;
    uint32_t id;            // core::hashName(name)
    const uint32_t *words;  // packed commands: a closed block (packed_command_writer.h)
    int wordCount;
    int polygons, vertices; // what one draw adds to the frame's 2048 / 6144
    int scaleShift;         // stored vertices are the model's divided by 2^scaleShift
    AABB bounds;            // the model's box, in its own units (after scaling back)

    // A mesh by name: the built-in primitives (BoxMesh, PlaneMesh, SphereMesh, CylinderMesh).
    // nullptr if there's none.
    static const Mesh *find(uint32_t id);
    static const Mesh *find(const char *name);
    // Every mesh, for the tools' lists.
    static int count();
    static const Mesh &at(int index);
};
