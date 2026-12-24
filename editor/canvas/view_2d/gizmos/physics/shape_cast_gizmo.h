// ShapeCastGizmo: a ShapeCast2D's shape where the cast starts, its outline where it ends, and the line
// between. The shape has the collision shape's handles (collision_shape_gizmo.h) and the end the ray's
// (ray_cast_gizmo.h); each drag goes to the gizmo whose handle it is.

#pragma once

#include "editor/canvas/view_2d/gizmos/physics/collision_shape_gizmo.h"
#include "editor/canvas/view_2d/gizmos/physics/ray_cast_gizmo.h"

class ShapeCastGizmo : public Gizmo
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

private:
    static constexpr int TARGET_HANDLE = 1000; // above every shape handle

    CollisionShapeGizmo shape_;
    RayCastGizmo target_;
    bool draggingTarget_ = false;
};
