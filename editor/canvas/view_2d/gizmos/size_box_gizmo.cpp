#include "editor/canvas/view_2d/gizmos/size_box_gizmo.h"

#include "editor/canvas/view_2d/gizmos/shape_geometry.h"
#include "duality/nodes/2d/on_screen/visible_on_screen_notifier2d.h"
#include "duality/nodes/gui/control.h"

#include <cmath>

namespace {

constexpr ImU32 BOX = IM_COL32(120, 170, 255, 255);

float toFloat(fx12 v) { return float(v.raw()) / 4096.0f; }

// The node's `size`; nullptr for a type without one.
Vector2 *sizeOf(Node &node)
{
    if (Control *c = node.as<Control>())
        return &c->size;
    if (VisibleOnScreenNotifier2D *n = node.as<VisibleOnScreenNotifier2D>())
        return &n->size;
    return nullptr;
}
const Vector2 *sizeOf(const Node &node) { return sizeOf(const_cast<Node &>(node)); }

// The box in the world: centre and half size.
bool box(const Node &node, CanvasPoint &centre, CanvasPoint &half)
{
    const Vector2 *size = sizeOf(node);
    if (!size)
        return false;
    const CanvasTransform t = CanvasTransform::of(*node.as<Node2D>());
    centre = {t.x, t.y};
    half = {toFloat(size->x) / 2, toFloat(size->y) / 2};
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

void SizeBoxGizmo::draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const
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

bool SizeBoxGizmo::contains(const Node &node, CanvasPoint world) const
{
    CanvasPoint c, h;
    return node.is<Control>() && box(node, c, h) && std::fabs(world.x - c.x) <= h.x && std::fabs(world.y - c.y) <= h.y;
}

bool SizeBoxGizmo::bounds(const Node &node, CanvasPoint &min, CanvasPoint &max) const
{
    CanvasPoint c, h;
    if (!box(node, c, h))
        return false;
    min = {c.x - h.x, c.y - h.y};
    max = {c.x + h.x, c.y + h.y};
    return true;
}

int SizeBoxGizmo::handleAt(const GizmoCanvas &canvas, const Node &node, CanvasPoint mouse) const
{
    CanvasPoint c, h;
    if (!box(node, c, h))
        return -1;
    for (int i = 0; i < 8; i++)
        if (gizmo_style::onHandle(canvas.screen(handlePoint(c, h, i)), mouse))
            return i;
    return -1;
}

void SizeBoxGizmo::begin(Node &node, int handle)
{
    if (const Vector2 *size = sizeOf(node))
    {
        active_ = &node;
        handle_ = handle;
        start_ = *size;
    }
}

void SizeBoxGizmo::drag(Node &node, int, CanvasPoint world, int grid)
{
    Vector2 *size = sizeOf(node);
    CanvasPoint c, h;
    if (!size || &node != active_ || !box(node, c, h))
        return;
    // About the centre: the side follows the mouse, the opposite one mirrors it.
    const float x = float(canvas_snap::toGrid(world.x, grid)), y = float(canvas_snap::toGrid(world.y, grid));
    if (changesWidth(handle_))
        size->x = std::max(1, canvas_snap::toPixel(2 * std::fabs(x - c.x)));
    if (changesHeight(handle_))
        size->y = std::max(1, canvas_snap::toPixel(2 * std::fabs(y - c.y)));
}

OrderedJson SizeBoxGizmo::finish(Node &node, std::string &label, std::string &)
{
    OrderedJson values = OrderedJson::object();
    const Vector2 *size = sizeOf(node);
    if (!size || &node != active_)
        return values;
    active_ = nullptr;
    if (*size != start_)
        values["size"] = shapePoint({toFloat(size->x), toFloat(size->y)});
    label = "Resize " + std::string(node.name());
    return values;
}

void SizeBoxGizmo::cancel(Node &node)
{
    if (Vector2 *size = sizeOf(node); size && &node == active_)
        *size = start_;
    active_ = nullptr;
}
