// SizeBoxGizmo: the box of a node with a `size`, centred on it, scale and rotation ignored, which the
// game doesn't draw: a Control's (nodes/gui/control.h: Button, and the game's GUI types) or a
// VisibleOnScreenNotifier2D's. The selected node has eight handles that resize it about its centre, as
// the engine places it (docs/editor-plan.md, section 5.6). A click in a control's box selects it; a
// notifier's covers the thing it watches, so clicks go through to that.

#pragma once

#include "duality/core/math/linalg/vector2.h"
#include "editor/canvas/view_2d/gizmos/gizmo.h"

class SizeBoxGizmo : public Gizmo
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

private:
    const Node *active_ = nullptr;
    int handle_ = -1;
    Vector2 start_; // the size when the drag began
};
