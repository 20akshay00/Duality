// MeshInstance3D: draws a mesh (render/mesh.h) where the node is (docs/3d.html, section 5f). The
// 3D renderer (nodes/tree/renderer_3d.h) visits each visible one in the main engine's tree and adds
// its matrix and its mesh's commands to the frame's list.
//
// Until materials (3D-9) a mesh is lit white by one fixed light from the upper left.

#pragma once

#include "duality/nodes/3d/node3d.h"
#include "duality/render/mesh.h"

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
};
