#include "editor/canvas/view_2d/gizmos/gizmo.h"

#include <cmath>

namespace gizmo_style {

void drawHandle(ImDrawList *draw, CanvasPoint at, bool hovered, bool small)
{
    const float h = small ? HANDLE_SIZE - 1.5f : HANDLE_SIZE;
    const ImVec2 a{at.x - h, at.y - h}, b{at.x + h, at.y + h};
    if (small)
    {
        draw->AddCircleFilled({at.x, at.y}, h, hovered ? HANDLE_HOVERED : IM_COL32(20, 20, 28, 220));
        draw->AddCircle({at.x, at.y}, h, hovered ? HANDLE_HOVERED : HANDLE, 12, 1.5f);
        return;
    }
    draw->AddRectFilled(a, b, hovered ? HANDLE_HOVERED : HANDLE);
    draw->AddRect(a, b, IM_COL32(20, 20, 28, 255));
}

bool onHandle(CanvasPoint at, CanvasPoint mouse)
{
    return std::abs(mouse.x - at.x) <= HANDLE_SIZE + 2 && std::abs(mouse.y - at.y) <= HANDLE_SIZE + 2;
}

ImU32 faint(ImU32 colour) { return (colour & 0x00FFFFFFu) | (ImU32(110) << IM_COL32_A_SHIFT); }

} // namespace gizmo_style
