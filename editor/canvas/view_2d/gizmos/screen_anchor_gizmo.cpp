#include "editor/canvas/view_2d/gizmos/screen_anchor_gizmo.h"

#include "duality/nodes/gui/screen_anchor2d.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace {

constexpr ImU32 MARK = IM_COL32(120, 220, 200, 255);

} // namespace

void ScreenAnchorGizmo::draw(const GizmoCanvas &canvas, const Node &node, bool selected, int) const
{
    const ScreenAnchor2D *anchor = node.as<ScreenAnchor2D>();
    if (!anchor)
        return;
    const CanvasTransform t = CanvasTransform::of(*anchor);
    const CanvasPoint a = canvas.screen({t.x, t.y});
    const ImU32 c = selected ? MARK : gizmo_style::faint(MARK);
    const float r = 4;
    canvas.draw->AddCircle({a.x, a.y}, r, c, 0, selected ? 2.0f : 1.0f);
    const Node *target = anchor->target.get();
    if (const Node2D *n2 = target ? target->as<Node2D>() : nullptr)
    {
        const CanvasTransform tt = CanvasTransform::of(*n2);
        const CanvasPoint b = canvas.screen({tt.x, tt.y});
        // Dashes from the anchor to the target.
        const float dx = b.x - a.x, dy = b.y - a.y, length = std::sqrt(dx * dx + dy * dy);
        for (float s = r; s < length; s += 8)
        {
            const float e = std::min(s + 4, length);
            canvas.draw->AddLine({a.x + dx * s / length, a.y + dy * s / length},
                                 {a.x + dx * e / length, a.y + dy * e / length}, c, 1.0f);
        }
    }
    else if (target && selected)
        canvas.draw->AddText({a.x + r + 3, a.y - ImGui::GetFontSize() / 2}, c,
                             (std::string("follows ") + target->name() + " (3D)").c_str());
}
