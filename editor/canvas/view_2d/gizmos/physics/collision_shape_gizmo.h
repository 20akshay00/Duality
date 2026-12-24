// CollisionShapeGizmo: a CollisionObject2D's shape (Area2D, StaticBody2D, CharacterBody2D), or a
// ShapeCast2D's where the cast starts (shape_cast_gizmo.h),
// drawn and edited on the canvas (docs/editor-plan.md, section 5.6), in the PC host's F2
// green. Handles on the selected one:
//
//   Circle         one on the rim: the radius
//   Rect           one on each edge and one on the corner: halfSize (the shape stays centred)
//   Capsule        one on the side (the radius) and one at each end (the height)
//   Polygon        one on each point (drag it), one at each edge's middle (drag to add a
//                  point there); Ctrl+click adds a point at the cursor, a right-click on a
//                  point removes it
//   WorldBoundary  none: the line through the node, with an arrow toward its "up" (the open
//                  side); turn it with the rotate tool
//
// A one-way shape shows an arrow toward its open side. Positions snap to the grid (in the
// world) and to whole pixels; radii and heights to whole pixels. A polygon the engine
// would refuse (not convex, a repeated point, more than 8 points) is drawn red while
// dragging and isn't written: the canvas says why.

#pragma once

#include "editor/canvas/view_2d/gizmos/gizmo.h"
#include "editor/canvas/view_2d/gizmos/shape_geometry.h"

class CollisionShapeGizmo : public Gizmo
{
public:
    void draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const override;
    bool contains(const Node &node, CanvasPoint world) const override;
    bool bounds(const Node &node, CanvasPoint &min, CanvasPoint &max) const override;

    int handleAt(const GizmoCanvas &canvas, const Node &node, CanvasPoint mouse) const override;
    void begin(Node &node, int handle) override;
    void drag(Node &node, int handle, CanvasPoint world, int grid) override;
    OrderedJson finish(Node &node, std::string &label, std::string &problem) override;
    void cancel(Node &node) override;

    GizmoEdit addAt(const Node &node, CanvasPoint world) const override;
    GizmoEdit removeHandle(const Node &node, int handle) const override;

    static constexpr int EDGE_HANDLES = 100; // a polygon's edge i: handle EDGE_HANDLES + i

private:
    // Handles in node space, numbered as handleAt returns them.
    static std::vector<CanvasPoint> handles(const ShapeParams &shape);
    static void apply(Node2D &node, const ShapeParams &shape); // into the live node

    const Node *active_ = nullptr; // the node being dragged
    ShapeParams start_, now_;
    int point_ = -1;               // a polygon's point being dragged
    std::string problem_;          // why the drag can't be written
};
