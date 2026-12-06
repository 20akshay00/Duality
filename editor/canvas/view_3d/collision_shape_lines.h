// The 3D view's collision shapes (3D-19): every CollisionObject3D's shape as lines for View3DRenderer,
// in the 2D canvas's shape green (the PC host's F2 colour), as Godot shows them.
//
//   Sphere         three circles, one across each of the node's axes
//   Box            its 12 edges
//   Capsule        a ring round each end's centre, four lines along the sides, half circles over the ends
//   WorldBoundary  a 4 m square of the plane with 1 m lines, and its up (the open side) from the centre
//   Mesh           each triangle edge once
//
// Sizes and scaling are the engine's (CollisionObject3D::computeWorldShape): a sphere scales by the
// node's largest scale, a capsule's round by the larger of x and z. Faint, the selected node's bright;
// where a surface hides a line it shows at a quarter, and lines lying on a surface count as in front
// (a "-col" mesh's edges on the floor drawn from it). Plain C++, tested in tests/editor/canvas/.

#pragma once

#include "editor/canvas/view_3d/orbit_camera.h"
#include "editor/canvas/view_3d/view_3d_renderer.h"

#include <vector>

class Node;

// In view pixels for a view `width` x `height` seen by `camera`, for `root` and everything under it
// that is visible.
std::vector<ViewLine> collisionShapeLines(const Node &root, const Node *selected, const OrbitCamera &camera,
                                          float width, float height);
