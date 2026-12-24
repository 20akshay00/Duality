// SoundRangeGizmo: how far an AudioStreamPlayer2D is heard, a circle of radius `maxDistance` around it: it
// sounds while the middle of the screen is inside. World pixels, whatever the node's scale, as the
// engine measures it. Handle: a point on the circle sets `maxDistance` (whole pixels, or the grid).

#pragma once

#include "editor/canvas/view_2d/gizmos/gizmo.h"

class SoundRangeGizmo : public Gizmo
{
public:
    void draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const override;
    bool bounds(const Node &node, CanvasPoint &min, CanvasPoint &max) const override;
    int handleAt(const GizmoCanvas &canvas, const Node &node, CanvasPoint mouse) const override;
    void begin(Node &node, int handle) override;
    void drag(Node &node, int handle, CanvasPoint world, int grid) override;
    OrderedJson finish(Node &node, std::string &label, std::string &problem) override;
    void cancel(Node &node) override;

private:
    const Node *active_ = nullptr;
    float start_ = 0;
};
