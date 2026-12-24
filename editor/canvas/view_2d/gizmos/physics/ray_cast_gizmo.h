// RayCastGizmo: a RayCast2D's ray, from the node to its targetPosition (in the node's
// space), with a handle on the tip to drag it (docs/editor-plan.md, section 5.6). It draws and
// drags a ShapeCast2D's the same way, for shape_cast_gizmo.h.

#pragma once

#include "editor/canvas/view_2d/gizmos/gizmo.h"

class RayCastGizmo : public Gizmo
{
public:
    void draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const override;
    int handleAt(const GizmoCanvas &canvas, const Node &node, CanvasPoint mouse) const override;
    void begin(Node &node, int handle) override;
    void drag(Node &node, int handle, CanvasPoint world, int grid) override;
    OrderedJson finish(Node &node, std::string &label, std::string &problem) override;
    void cancel(Node &node) override;

private:
    const Node *active_ = nullptr;
    CanvasPoint start_;
};
