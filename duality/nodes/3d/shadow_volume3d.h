// ShadowVolume3D: a mesh drawn as a shadow volume (docs/learning/3d.html, section 5i). The 3D renderer
// (nodes/servers/renderer_3d.cpp) sends its mesh with a material of its own that has `shadowVolume` set:
// twice, the mask then the shadow, after the solid meshes and before the see-through ones.
//
// Its shadow's polygon ID is its parent's: a MeshInstance3D parent's first material's polygonId, so the
// caster, which has that ID, is not darkened by its own shadow. A parent with ID 0, or no mesh parent,
// gives ID 1 (0 is the mask's). It copies the parent material's outlineColor too, so the renderer's
// outline groups give the shadow and the caster the same ID.

#pragma once

#include "duality/core/color.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/render/3d/mesh.h"
#include "duality/render/3d/standard_material_3d.h"

/// Darkens the solid 3D surfaces inside its shape: a shadow under a character.
///
/// The DS's 3D hardware has no shadow maps; it draws shadows as volumes. This node is a shape, a
/// cylinder unless `mesh` gives another: every solid surface that passes through it is darkened in
/// `shadowColor`. Make it a child of the character's MeshInstance3D and stretch it down through the
/// floor (the built-in cylinder is 1 metre across and 2 tall, centred on the node). Let its top reach
/// above the feet as far as the ground can rise across it (half its width on a 45-degree slope), or the
/// shadow is cut off on the uphill side. Its shadow skips
/// surfaces with the parent material's `polygonId`, so the character itself stays lit: give the
/// character's material a polygonId of 1 or more, and the floor another.
///
///     { "name": "Shadow", "type": "ShadowVolume3D",
///       "props": { "position": [0, -1.2, 0], "scale": [0.8, 0.5, 0.8] } }
///
/// The shape must be closed (a box, sphere, cylinder or closed model), and a line of sight must cross
/// it at most twice. A surface hidden behind another inside the shape isn't darkened. Each volume costs
/// its mesh's polygons twice: a cylinder is 34 quads and 32 triangles each time.
class ShadowVolume3D : public Node3D
{
    DL_NODE(ShadowVolume3D, Node3D)

public:
    /// The shadow's shape: none for the built-in CylinderMesh, or BoxMesh, SphereMesh or a closed model's
    /// mesh. Scale the node to size it.
    const Mesh *mesh = nullptr;
    /// The shadow's colour and opacity (alpha). The DS draws it at most 30/31 opaque.
    Color shadowColor = Color(0, 128);

    // The mesh drawn: `mesh`, else the built-in cylinder.
    const Mesh *volumeMesh() const;
    // The material it's drawn with: shadowColor, `shadowVolume` set, the polygon ID described above.
    const StandardMaterial3D &material() const;

    // The renderer's split of the global basis (renderer_3d::meshMatrix); not for games.
    mutable RotationScaleCache drawnSplit;

private:
    mutable StandardMaterial3D material_; // refreshed by material(): the parent's ID may change any frame
};
