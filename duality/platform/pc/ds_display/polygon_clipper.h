// Clipping a polygon to the view volume, as the DS geometry engine does before it stores the
// polygon (docs/learning/3d.html, section 5d; GBATEK "DS 3D Polygon Definitions by Vertices", Clipping).
// PC only (GeometryEngine).
//
// The view volume in clip space is -w <= x, y, z <= w. Each plane in turn cuts the polygon
// (Sutherland-Hodgman): the vertices beyond it are replaced by the two points where the
// polygon's edges cross it, so a quad cut by all six planes has at most 10 vertices.
//
// Where GBATEK is silent (our choices, docs/3d-plan.md "Made in 3D-5"):
//   - the planes in the order near, far, left, right, bottom, top;
//   - a vertex ON a plane is inside;
//   - a new vertex interpolates position, colour and texture coordinates linearly in clip space
//     by d_in / (d_in - d_out) (d: the distance to the plane, w - x and so on), truncated
//     toward zero, and lands exactly on the plane (its coordinate set to +-w).

#pragma once

#include <cstdint>

struct GxClipVertex
{
    int32_t x = 0, y = 0, z = 0, w = 0; // clip space, 20.12
    int32_t r = 0, g = 0, b = 0;        // 0..63
    int32_t s = 0, t = 0;               // 1.11.4
    bool operator==(const GxClipVertex &) const = default;
};

namespace polygon_clipper {

constexpr int MAX_VERTICES = 10;

// True if any vertex lies beyond the far plane (z > w): with POLYGON_ATTR's "far plane
// clipped" bit clear, the DS hides such a polygon whole.
bool crossesFarPlane(const GxClipVertex *vertices, int count);

// True if every vertex is inside the view volume (nothing to cut).
bool inside(const GxClipVertex *vertices, int count);

// Cuts `count` vertices (3 or 4) to the view volume into `out` (MAX_VERTICES); returns how many
// are left: 0 when the polygon is wholly outside.
int clip(const GxClipVertex *vertices, int count, GxClipVertex *out);

} // namespace polygon_clipper
