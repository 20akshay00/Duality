#include "editor/canvas/gizmos/camera_gizmo.h"

#include "duality/nodes/2d/camera2d.h"

#include <algorithm>
#include <cmath>

namespace {

// The defaults (±100000) mean "no limit".
constexpr int NONE = 100000;
bool isSet(int limit) { return std::abs(limit) < NONE; }

// Handles 0-3: left, top, right, bottom. The camera's field for each, and its name.
int &limit(Camera2D &c, int handle)
{
    switch (handle)
    {
    case 0: return c.limitLeft;
    case 1: return c.limitTop;
    case 2: return c.limitRight;
    default: return c.limitBottom;
    }
}
int limitOf(const Camera2D &c, int handle)
{
    return handle == 0 ? c.limitLeft : handle == 1 ? c.limitTop : handle == 2 ? c.limitRight : c.limitBottom;
}
const char *LIMIT_NAMES[4] = {"limitLeft", "limitTop", "limitRight", "limitBottom"};

// The world point of a set limit's handle: on its side, in the middle of the other two
// limits (or level with the camera when they aren't set).
CanvasPoint handlePoint(const Camera2D &c, int handle)
{
    const CanvasTransform t = CanvasTransform::of(c);
    const float midX = isSet(c.limitLeft) && isSet(c.limitRight) ? float(c.limitLeft + c.limitRight) / 2 : t.x;
    const float midY = isSet(c.limitTop) && isSet(c.limitBottom) ? float(c.limitTop + c.limitBottom) / 2 : t.y;
    switch (handle)
    {
    case 0: return {float(c.limitLeft), midY};
    case 1: return {midX, float(c.limitTop)};
    case 2: return {float(c.limitRight), midY};
    default: return {midX, float(c.limitBottom)};
    }
}

} // namespace

void CameraGizmo::draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const
{
    const Camera2D *camera = node.as<Camera2D>();
    if (!camera)
        return;
    bool any = false;
    for (int i = 0; i < 4; i++)
        any = any || isSet(limitOf(*camera, i));
    if (!any)
        return;
    const float far = 20000;
    auto side = [&](int v, float fallback) { return isSet(v) ? float(v) : fallback; };
    const CanvasPoint a = canvas.screen({side(camera->limitLeft, -far), side(camera->limitTop, -far)});
    const CanvasPoint b = canvas.screen({side(camera->limitRight, far), side(camera->limitBottom, far)});
    const ImU32 col = selected ? gizmo_style::LIMITS : gizmo_style::faint(gizmo_style::LIMITS);
    canvas.draw->AddRect({a.x, a.y}, {b.x, b.y}, col, 0, 0, selected ? 2.0f : 1.0f);
    if (!selected)
        return;
    canvas.draw->AddText({a.x + 4, a.y + 2}, col, "camera limits");
    for (int i = 0; i < 4; i++)
        if (isSet(limitOf(*camera, i)))
            gizmo_style::drawHandle(canvas.draw, canvas.screen(handlePoint(*camera, i)), hoveredHandle == i);
}

int CameraGizmo::handleAt(const GizmoCanvas &canvas, const Node &node, CanvasPoint mouse) const
{
    const Camera2D *camera = node.as<Camera2D>();
    if (!camera)
        return -1;
    for (int i = 0; i < 4; i++)
        if (isSet(limitOf(*camera, i)) && gizmo_style::onHandle(canvas.screen(handlePoint(*camera, i)), mouse))
            return i;
    return -1;
}

void CameraGizmo::begin(Node &node, int handle)
{
    if (Camera2D *camera = node.as<Camera2D>(); camera && handle >= 0 && handle < 4)
    {
        active_ = &node;
        handle_ = handle;
        start_ = limit(*camera, handle);
    }
}

void CameraGizmo::drag(Node &node, int, CanvasPoint world, int grid)
{
    Camera2D *camera = node.as<Camera2D>();
    if (!camera || &node != active_)
        return;
    // Limits are world pixels; a side can't pass the opposite one.
    const bool vertical = handle_ == 0 || handle_ == 2;
    int v = canvas_snap::toPixel(float(canvas_snap::toGrid(vertical ? world.x : world.y, grid)));
    if (handle_ == 0)
        v = std::min(v, camera->limitRight - 1);
    if (handle_ == 1)
        v = std::min(v, camera->limitBottom - 1);
    if (handle_ == 2)
        v = std::max(v, camera->limitLeft + 1);
    if (handle_ == 3)
        v = std::max(v, camera->limitTop + 1);
    limit(*camera, handle_) = v;
}

OrderedJson CameraGizmo::finish(Node &node, std::string &label, std::string &)
{
    OrderedJson values = OrderedJson::object();
    Camera2D *camera = node.as<Camera2D>();
    if (!camera || &node != active_)
        return values;
    active_ = nullptr;
    if (limit(*camera, handle_) != start_)
        values[LIMIT_NAMES[handle_]] = limit(*camera, handle_);
    label = std::string("Set ") + LIMIT_NAMES[handle_];
    return values;
}

void CameraGizmo::cancel(Node &node)
{
    if (Camera2D *camera = node.as<Camera2D>(); camera && &node == active_)
        limit(*camera, handle_) = start_;
    active_ = nullptr;
}
