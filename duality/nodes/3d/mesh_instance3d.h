// MeshInstance3D: draws a mesh (render/3d/mesh.h) where the node is (docs/learning/3d.html, sections 5f and
// 5h). The 3D renderer (nodes/servers/renderer_3d.h) visits each visible one in the main engine's tree
// and adds its material, its matrix and its mesh's commands to the frame's list.
//
// Its materials' textures (one per surface) are held in 3D texture memory while the node is in the
// tree (their quad forms: Texture::acquireQuad); a mesh, material or texture changed by a script is
// picked up the next frame (engineProcess compares).

#pragma once

#include "duality/nodes/3d/node3d.h"
#include "duality/render/3d/mesh.h"
#include "duality/render/3d/standard_material_3d.h"

class Texture;

/// Draws a 3D shape where the node is.
///
/// The visible part of a 3D scene: choose a `mesh`, size it with the node's `scale` and turn it with its
/// `rotation`. The built-in meshes are BoxMesh, PlaneMesh, SphereMesh and CylinderMesh; a model in models/
/// gives meshes named "MODEL/MESH", each part with its own material. `materialOverride` names a material
/// from materials/ for colour, texture and shading, replacing a model's own (none: the model's, or plain
/// white, lit), and `layers` chooses which `DirectionalLight3D`s light it.
///
///     { "name": "Ball", "type": "MeshInstance3D",
///       "props": { "mesh": "SphereMesh", "materialOverride": "toon", "scale": [1.6, 1.6, 1.6] } }
///
/// Materials are shared: changing one in code changes every mesh that uses it, so a script that wants
/// its own look points `materialOverride` at a material of its own. A material or texture changed by a
/// script shows from the next frame.
///
/// The 3D hardware draws at most 2048 polygons (a quad counts as one) and 6144 vertices (corner points)
/// a frame; past that it drops the rest. Every drawn mesh counts: a box is 6 quads, a sphere 128
/// polygons and 480 vertices. The resource monitor shows the totals. A material's texture is held in 3D
/// texture memory while the node is in the tree, and how much of that there is depends on the VRAM
/// recipe (up to 512 KB).
class MeshInstance3D : public Node3D
{
    DL_NODE(MeshInstance3D, Node3D)

public:
    /// The shape drawn: a built-in BoxMesh (1 metre a side), PlaneMesh (2 x 2 metres, facing up),
    /// SphereMesh (1 metre across) or CylinderMesh (1 metre across, 2 tall), or a model's mesh
    /// ("ship/Hull", from models/ship.glb). Scale the node to size it.
    const Mesh *mesh = nullptr;
    /// How its surface looks: a material from materials/ (colour, texture, shading, see-through), used for
    /// every part of the mesh. None: a model's own materials, or plain white, lit.
    StandardMaterial3D *materialOverride = nullptr;
    /// Which lights light it: a DirectionalLight3D lights it when its lightCullMask shares a bit with
    /// these.
    /// @flags meshLayers
    int layers = 1;

    // The material a surface is drawn with: materialOverride, else the surface's own (a converted
    // model's), else the default (white, Lambert). Surfaces' own materials are found while the node
    // is in the tree (and again when a script changes `mesh`).
    const StandardMaterial3D &material(int surface = 0) const;

    // The renderer's split of the global basis (renderer_3d::meshMatrix); not for games.
    mutable RotationScaleCache drawnSplit;

protected:
    void engineEnterTree() override;
    void engineExitTree() override;
    void engineProcess() override;

private:
    void findSurfaceMaterials();
    void holdTextures();
    void releaseTextures();
    const Mesh *materialsOf_ = nullptr;                                 // the mesh surfaceMaterials_ were found for
    StandardMaterial3D *surfaceMaterials_[Mesh::MAX_SURFACES] = {};     // its surfaces' own (nullptr: none)
    Texture *heldTextures_[Mesh::MAX_SURFACES] = {};                    // their quad forms acquired
};
