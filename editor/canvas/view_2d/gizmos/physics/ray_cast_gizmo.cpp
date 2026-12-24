#include "editor/canvas/view_2d/gizmos/physics/ray_cast_gizmo.h"

#include "duality/nodes/2d/physics/ray_cast2d.h"
#include "duality/nodes/2d/physics/shape_cast2d.h"
#include "editor/canvas/view_2d/gizmos/shape_geometry.h"

#include <cmath>

namespace {

float toFloat(fx12 v) { return float(v.raw()) / 4096.0f; }
fx12 toFx(float v) { return fx12::fromRaw(int32_t(std::lround(v * 4096.0f))); }
CanvasPoint pointOf(Vector2 v) { return {toFloat(v.x), toFloat(v.y)}; }

// The cast's targetPosition: a RayCast2D's or a ShapeCast2D's; null for another node.
Vector2 *targetOf(Node &node)
{
    if (RayCast2D *ray = node.as<RayCast2D>())
        return &ray->targetPosition;
    ShapeCast2D *cast = node.as<ShapeCast2D>();
    return cast ? &cast->targetPosition : nullptr;
}
const Vector2 *targetOf(const Node &node) { return targetOf(const_cast<Node &>(node)); }

} // namespace

void RayCastGizmo::draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const
{
    const Vector2 *target = targetOf(node);
    if (!target)
        return;
    const CanvasTransform t = CanvasTransform::of(*node.as<Node2D>());
    const CanvasPoint from = canvas.screen({t.x, t.y}), to = canvas.screen(t.apply(pointOf(*target)));
    const ImU32 c = selected ? gizmo_style::RAY : gizmo_style::faint(gizmo_style::RAY);
    canvas.draw->AddLine({from.x, from.y}, {to.x, to.y}, c, selected ? 2.0f : 1.0f);
    const float dx = to.x - from.x, dy = to.y - from.y, len = std::hypot(dx, dy);
    if (len > 8)
    {
        const float ux = dx / len, uy = dy / len, h = 7;
        canvas.draw->AddTriangleFilled({to.x, to.y}, {to.x - ux * h - uy * h * 0.5f, to.y - uy * h + ux * h * 0.5f},
                                       {to.x - ux * h + uy * h * 0.5f, to.y - uy * h - ux * h * 0.5f}, c);
    }
    if (selected)
        gizmo_style::drawHandle(canvas.draw, to, hoveredHandle == 0);
}

int RayCastGizmo::handleAt(const GizmoCanvas &canvas, const Node &node, CanvasPoint mouse) const
{
    const Vector2 *target = targetOf(node);
    if (!target)
        return -1;
    return gizmo_style::onHandle(canvas.screen(CanvasTransform::of(*node.as<Node2D>()).apply(pointOf(*target))), mouse) ? 0 : -1;
}

void RayCastGizmo::begin(Node &node, int)
{
    if (const Vector2 *target = targetOf(node))
    {
        active_ = &node;
        start_ = pointOf(*target);
    }
}

void RayCastGizmo::drag(Node &node, int, CanvasPoint world, int grid)
{
    Vector2 *target = targetOf(node);
    if (!target || &node != active_)
        return;
    const CanvasTransform t = CanvasTransform::of(*node.as<Node2D>());
    const CanvasPoint snapped{float(canvas_snap::toGrid(world.x, grid)), float(canvas_snap::toGrid(world.y, grid))};
    const CanvasPoint local = t.applyInverse(snapped);
    *target = {toFx(float(canvas_snap::toPixel(local.x))), toFx(float(canvas_snap::toPixel(local.y)))};
}

OrderedJson RayCastGizmo::finish(Node &node, std::string &label, std::string &)
{
    OrderedJson values = OrderedJson::object();
    Vector2 *target = targetOf(node);
    if (!target || &node != active_)
        return values;
    active_ = nullptr;
    const CanvasPoint now = pointOf(*target);
    if (now.x != start_.x || now.y != start_.y)
        values["targetPosition"] = shapePoint(now);
    label = "Move cast target";
    return values;
}

void RayCastGizmo::cancel(Node &node)
{
    if (Vector2 *target = targetOf(node); target && &node == active_)
        *target = {toFx(start_.x), toFx(start_.y)};
    active_ = nullptr;
}
