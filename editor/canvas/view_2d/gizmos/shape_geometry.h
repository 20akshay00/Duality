// The geometry of collision shapes as the canvas draws and edits them (docs/editor-plan.md,
// section 5.6; the engine's shapes: nodes/2d/physics/collision_object2d.h). Plain maths in floats,
// no ImGui: tested in tests/editor/canvas/.
//
// A shape, in its node's own space, is a convex polygon grown by a radius, as in the
// engine (core/math/geometry/convex_polygon.h):
//
//   Circle      one point (the centre), grown by the radius
//   Rect        its four corners, ±halfSize
//   Capsule     the segment between its end circles' centres, grown by the radius;
//               upright, `height` from end to end
//   Polygon     its points
//   WorldBoundary  no outline: a line through the node (drawn by the gizmo)
//
// Polygons are checked as the engine checks them (convex, no repeated point, at most
// MAX_POLYGON_POINTS), so the editor refuses what the game would panic on.

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h"
#include "duality/nodes/2d/physics/collision_object2d.h"
#include "duality/nodes/2d/physics/shape_cast2d.h"
#include "editor/canvas/view_2d/canvas_view.h"

#include <string>
#include <vector>

struct ShapeParams
{
    CollisionShape kind = CollisionShape::Circle;
    float radius = 8;
    CanvasPoint half{8, 8};
    float height = 32;
    std::vector<CanvasPoint> polygon;

    // The node's current values: a CollisionObject2D's or a ShapeCast2D's (hasShape).
    static ShapeParams of(const Node2D &node);
};

// Does the node have a shape to edit (a CollisionObject2D or a ShapeCast2D)? Null if not.
const Node2D *shapeOwner(const Node &node);

struct LocalShape
{
    std::vector<CanvasPoint> points; // node space; empty for a world boundary (or a polygon with none)
    float radius = 0;                // grown by this much
};

LocalShape localShape(const ShapeParams &shape);

// Is node-space point `p` inside the shape (or on its edge)?
bool shapeContains(const LocalShape &shape, CanvasPoint p);

// Why the engine would refuse these polygon points ("" if it wouldn't).
std::string polygonProblem(const std::vector<CanvasPoint> &points);

// Where a point at `p` goes in a polygon: the index to insert it at, after the point
// that starts the nearest edge (the end, for fewer than three points).
int polygonInsertIndex(const std::vector<CanvasPoint> &points, CanvasPoint p);

// A value as a scene file writes it: whole numbers as integers, others rounded to fx12.
OrderedJson shapeNumber(float v);
OrderedJson shapePoint(CanvasPoint p);
OrderedJson shapePoints(const std::vector<CanvasPoint> &points);
