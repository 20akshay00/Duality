// CameraGizmo: a Camera2D's limits (limitLeft/Top/Right/Bottom), drawn as a rectangle
// when any is set (docs/editor-plan.md, section 5.6). The screens it shows are already
// drawn by the canvas as the top and bottom frames. No handles yet: limits are typed in
// the inspector.

#pragma once

#include "editor/canvas/gizmos/gizmo.h"

class CameraGizmo : public Gizmo
{
public:
    void draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const override;
};
