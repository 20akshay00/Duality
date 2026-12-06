#include "editor/canvas/view_2d/gizmos/parallax_gizmo.h"

#include "duality/nodes/2d/canvas/parallax2d.h"

#include <cstdio>

namespace {

constexpr ImU32 MARK = IM_COL32(180, 140, 255, 255);

float toFloat(fx12 v) { return float(v.raw()) / 4096.0f; }

} // namespace

void ParallaxGizmo::draw(const GizmoCanvas &canvas, const Node &node, bool selected, int) const
{
    const Parallax2D *p = node.as<Parallax2D>();
    if (!p)
        return;
    const CanvasTransform t = CanvasTransform::of(*p);
    const CanvasPoint o = canvas.screen({t.x, t.y});
    const ImU32 c = selected ? MARK : gizmo_style::faint(MARK);
    // A diamond at its origin, and the scale beside it.
    const float r = 5;
    canvas.draw->AddQuad({o.x, o.y - r}, {o.x + r, o.y}, {o.x, o.y + r}, {o.x - r, o.y}, c, selected ? 2.0f : 1.0f);
    char text[48];
    std::snprintf(text, sizeof text, "parallax %g x %g", double(toFloat(p->scrollScale.x)),
                  double(toFloat(p->scrollScale.y)));
    canvas.draw->AddText({o.x + r + 3, o.y - ImGui::GetFontSize() / 2}, c, text);
}
