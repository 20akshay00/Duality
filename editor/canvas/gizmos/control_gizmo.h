// ControlGizmo: a Control's box (Button, and the game's GUI types), which the game doesn't
// draw: `size`, centred on the node, scale and rotation ignored (nodes/gui/control.h). Drawn
// so a control can be seen and clicked; the selected one has eight handles that resize it
// about its centre, as the engine places it (docs/editor-plan.md, section 5.6).

#pragma once

#include "editor/canvas/gizmos/gizmo.h"
#include "duality/core/math/vector2.h"

class ControlGizmo : public Gizmo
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
