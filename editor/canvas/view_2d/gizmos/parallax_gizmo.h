// ParallaxGizmo: a Parallax2D's scroll scale, written at its origin with a marker
// ("parallax 0.5 x 1"). The world view shows its children where the scene places them, as
// if the camera hadn't moved; the Screens view shows them scrolled, as the DS draws them
// (docs/editor-plan.md, section 5.6).

#pragma once

#include "editor/canvas/view_2d/gizmos/gizmo.h"

class ParallaxGizmo : public Gizmo
{
public:
    void draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const override;
};
