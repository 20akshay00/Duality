// LabelGizmo: a Label's wrap width (`width`). The selected label shows the lines its text wraps between and a
// handle on the edge that moves; with no width yet, the handle sits at the text's end, and dragging it
// starts the wrapping. Dragged back to the position it is 0 again: no wrapping.

#pragma once

#include "editor/canvas/view_2d/gizmos/gizmo.h"

class LabelGizmo : public Gizmo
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
    int start_ = 0; // the width when the drag began
};
