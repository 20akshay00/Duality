// The 3D renderer: walks a tree once per frame and adds its 3D nodes to the frame's geometry
// command list (docs/3d.html, section 5f). SceneStage::render() runs it for the main engine's tree,
// after process() and propagation and after any raw commands the game added (tree()->geometry()),
// just before the list is ended.
//
// What it adds, when the tree has a camera:
//   VIEWPORT (the whole screen), the camera's projection (MTX_MODE 0, MTX_LOAD_4x4),
//   the default light and material (until 3D-9: one white light from the upper left, fixed to the
//   camera; white diffuse, dark grey ambient), the polygon attributes (lit by light 0, front faces,
//   solid), no texture; then per visible MeshInstance3D with a mesh:
//     MTX_LOAD_4x3 [rotation | translation] relative to the camera (position and vector matrices),
//     MTX_SCALE    its scale times 2^scaleShift (the position matrix alone: normals keep length 1),
//     the mesh's packed commands.
//
// Camera-relative (the 3D-2 rule): the translation is R^-1 (p - c), the camera's inverse rotation
// applied to the difference of the two global origins (exact), so every value the hardware sees
// stays the size of the distance from the camera. (R^-1 p - R^-1 c would differ only by a truncated
// step per product: the same matrix's error cancels. docs/3d.html, section 5f.)

#pragma once

#include "duality/core/math/transform3d.h"

class GeometryList;
class Node;

namespace renderer_3d {

// A basis as a rotation times a scale along its own axes (columns divided by their lengths).
// False when a column is zero: nothing to draw. Shear isn't represented.
bool splitRotationScale(const Basis &basis, Basis &rotation, Vector3 &scale);

// The camera's side of the view transform, worked out once per frame.
struct CameraView
{
    Basis inverseRotation; // R^-1: the camera's rotation, transposed
    Vector3 origin;        // c
};
CameraView cameraView(const Transform3D &camera);

// What a mesh's matrix is: the transform loaded (rotation and translation, camera-relative) and the
// scale applied after it. False when the node's scale is zero on an axis.
struct MeshMatrix
{
    Transform3D loaded;
    Vector3 scale;
};
bool meshMatrix(const CameraView &view, const Transform3D &mesh, int scaleShift, MeshMatrix &out);

// Adds the tree's 3D picture to `list` (nothing without a Camera3D).
void build(const Node &root, GeometryList &list);

} // namespace renderer_3d
