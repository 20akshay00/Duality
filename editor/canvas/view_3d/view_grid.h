// The 3D view's ground grid and axes (docs/learning/3d.html, section 5k), as lines for View3DRenderer to draw
// behind what is nearer: 1 m squares (10 m from far away) on y = 0 around the pivot, fading out with
// distance, every tenth line brighter; the axes through the origin, x red, y green, z blue. Plain
// C++, tested in tests/editor/canvas/.

#pragma once

#include "editor/canvas/view_3d/orbit_camera.h"
#include "editor/canvas/view_3d/view_3d_renderer.h"

#include <vector>

// In view pixels for a view `width` x `height` seen by `camera`.
std::vector<ViewLine> viewGridLines(const OrbitCamera &camera, float width, float height);
