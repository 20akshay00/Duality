// CameraGizmo: a Camera2D's limits (limitLeft/Top/Right/Bottom), drawn as a rectangle
// when any is set (docs/editor-plan.md, section 5.6). The screens it shows are already
// drawn by the canvas as the top and bottom frames. The selected camera has a handle on
// each limit that is set, dragged to move that side; an unset one (the ±100000 default) is
// typed in the inspector first.

#pragma once

#include "editor/canvas/view_2d/gizmos/gizmo.h"

class CameraGizmo : public Gizmo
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
    int handle_ = -1;
    int start_ = 0; // the limit's value when the drag began
};
