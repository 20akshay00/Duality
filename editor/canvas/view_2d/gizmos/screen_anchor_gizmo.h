// ScreenAnchorGizmo: where a ScreenAnchor2D's target is. A 2D target: a line from the anchor to it
// (the preview has already moved the anchor there, plus its offset); a 3D one: its name beside the
// anchor, as the world view has no 3D picture to point into.

#pragma once

#include "editor/canvas/view_2d/gizmos/gizmo.h"

class ScreenAnchorGizmo : public Gizmo
{
public:
    void draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const override;
};
