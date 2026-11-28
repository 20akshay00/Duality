#include "editor/canvas/gizmos/control_gizmo.h"

#include "editor/canvas/gizmos/shape_geometry.h"
#include "duality/nodes/gui/control.h"

#include <cmath>

namespace {

constexpr ImU32 BOX = IM_COL32(120, 170, 255, 255);

float toFloat(fx12 v) { return float(v.raw()) / 4096.0f; }

// The box in the world: centre and half size.
bool box(const Node &node, CanvasPoint &centre, CanvasPoint &half)
{
    const Control *c = node.as<Control>();
    if (!c)
        return false;
    const CanvasTransform t = CanvasTransform::of(*c);
    centre = {t.x, t.y};
    half = {toFloat(c->size.x) / 2, toFloat(c->size.y) / 2};
    return true;
}

// Handles 0-3: the corners (top-left, clockwise); 4-7: the sides' middles (top, right,
// bottom, left). Their world points.
CanvasPoint handlePoint(CanvasPoint c, CanvasPoint h, int i)
{
    static const float SX[8] = {-1, 1, 1, -1, 0, 1, 0, -1};
    static const float SY[8] = {-1, -1, 1, 1, -1, 0, 1, 0};
    return {c.x + SX[i] * h.x, c.y + SY[i] * h.y};
}

bool changesWidth(int handle) { return handle != 4 && handle != 6; }
bool changesHeight(int handle) { return handle != 5 && handle != 7; }

} // namespace

void ControlGizmo::draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const
{
    CanvasPoint c, h;
    if (!box(node, c, h))
        return;
    const CanvasPoint a = canvas.screen({c.x - h.x, c.y - h.y}), b = canvas.screen({c.x + h.x, c.y + h.y});
    const ImU32 colour = selected ? BOX : gizmo_style::faint(BOX);
    canvas.draw->AddRect({a.x, a.y}, {b.x, b.y}, colour, 0, 0, selected ? 1.5f : 1.0f);
    if (selected)
        for (int i = 0; i < 8; i++)
            gizmo_style::drawHandle(canvas.draw, canvas.screen(handlePoint(c, h, i)), hoveredHandle == i, i >= 4);
}

bool ControlGizmo::contains(const Node &node, CanvasPoint world) const
{
    CanvasPoint c, h;
    return box(node, c, h) && std::fabs(world.x - c.x) <= h.x && std::fabs(world.y - c.y) <= h.y;
}

bool ControlGizmo::bounds(const Node &node, CanvasPoint &min, CanvasPoint &max) const
{
    CanvasPoint c, h;
    if (!box(node, c, h))
        return false;
    min = {c.x - h.x, c.y - h.y};
    max = {c.x + h.x, c.y + h.y};
    return true;
}

int ControlGizmo::handleAt(const GizmoCanvas &canvas, const Node &node, CanvasPoint mouse) const
{
    CanvasPoint c, h;
    if (!box(node, c, h))
        return -1;
    for (int i = 0; i < 8; i++)
        if (gizmo_style::onHandle(canvas.screen(handlePoint(c, h, i)), mouse))
            return i;
    return -1;
}

void ControlGizmo::begin(Node &node, int handle)
{
    if (const Control *c = node.as<Control>())
    {
        active_ = &node;
        handle_ = handle;
        start_ = c->size;
    }
}

void ControlGizmo::drag(Node &node, int, CanvasPoint world, int grid)
{
    Control *control = node.as<Control>();
    CanvasPoint c, h;
    if (!control || &node != active_ || !box(node, c, h))
        return;
    // About the centre: the side follows the mouse, the opposite one mirrors it.
    const float x = float(canvas_snap::toGrid(world.x, grid)), y = float(canvas_snap::toGrid(world.y, grid));
    if (changesWidth(handle_))
        control->size.x = std::max(1, canvas_snap::toPixel(2 * std::fabs(x - c.x)));
    if (changesHeight(handle_))
        control->size.y = std::max(1, canvas_snap::toPixel(2 * std::fabs(y - c.y)));
}

OrderedJson ControlGizmo::finish(Node &node, std::string &label, std::string &)
{
    OrderedJson values = OrderedJson::object();
    const Control *control = node.as<Control>();
    if (!control || &node != active_)
        return values;
    active_ = nullptr;
    if (control->size != start_)
        values["size"] = shapePoint({toFloat(control->size.x), toFloat(control->size.y)});
    label = "Resize " + std::string(control->name());
    return values;
}

void ControlGizmo::cancel(Node &node)
{
    if (Control *control = node.as<Control>(); control && &node == active_)
        control->size = start_;
    active_ = nullptr;
}
