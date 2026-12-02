// MeshInstance3D: draws a mesh (render/mesh.h) where the node is (docs/3d.html, sections 5f and
// 5h). The 3D renderer (nodes/tree/renderer_3d.h) visits each visible one in the main engine's tree
// and adds its material, its matrix and its mesh's commands to the frame's list.
//
// Its material's texture is held in 3D texture memory while the node is in the tree (its quad
// form: Texture::acquireQuad); a material or texture changed by a script is picked up the next
// frame (engineProcess compares).

#pragma once

#include "duality/nodes/3d/node3d.h"
#include "duality/render/mesh.h"
#include "duality/render/standard_material_3d.h"

class Texture;

/// Draws a 3D shape where the node is.
///
/// Every drawn mesh counts towards the 3D hardware's limits per frame: 2048 polygons and 6144 vertices
/// (the resource monitor shows them).
class MeshInstance3D : public Node3D
{
    DL_NODE(MeshInstance3D, Node3D)

public:
    /// The shape drawn: a built-in BoxMesh (1 metre a side), PlaneMesh (2 x 2 metres, facing up),
    /// SphereMesh (1 metre across) or CylinderMesh (1 metre across, 2 tall). Scale the node to size it.
    const Mesh *mesh = nullptr;
    /// How its surface looks: a material from materials/ (colour, texture, shading, see-through). None:
    /// plain white, lit.
    StandardMaterial3D *materialOverride = nullptr;
    /// Which lights light it: a DirectionalLight3D lights it when its lightCullMask shares a bit with
    /// these.
    int layers = 1;

    // The material drawn with (materialOverride, or the default: white, Lambert).
    const StandardMaterial3D &material() const;

protected:
    void engineEnterTree() override;
    void engineExitTree() override;
    void engineProcess() override;

private:
    void holdTexture(Texture *texture);
    Texture *heldTexture_ = nullptr; // its quad form acquired
};
