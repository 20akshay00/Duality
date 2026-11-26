#include "editor/canvas/gizmos/camera_gizmo.h"

#include "duality/nodes/2d/camera2d.h"

#include <algorithm>

void CameraGizmo::draw(const GizmoCanvas &canvas, const Node &node, bool selected, int) const
{
    const Camera2D *camera = node.as<Camera2D>();
    if (!camera)
        return;
    // The defaults (±100000) mean "no limit": such a side is drawn far away.
    constexpr int NONE = 100000;
    const bool any = camera->limitLeft > -NONE || camera->limitTop > -NONE || camera->limitRight < NONE ||
                     camera->limitBottom < NONE;
    if (!any)
        return;
    const float far = 20000;
    auto side = [&](int v, float fallback) { return std::abs(v) >= NONE ? fallback : float(v); };
    const CanvasPoint a = canvas.screen({side(camera->limitLeft, -far), side(camera->limitTop, -far)});
    const CanvasPoint b = canvas.screen({side(camera->limitRight, far), side(camera->limitBottom, far)});
    const ImU32 c = selected ? gizmo_style::LIMITS : gizmo_style::faint(gizmo_style::LIMITS);
    canvas.draw->AddRect({a.x, a.y}, {b.x, b.y}, c, 0, 0, selected ? 2.0f : 1.0f);
    if (selected)
        canvas.draw->AddText({a.x + 4, a.y + 2}, c, "camera limits");
}
