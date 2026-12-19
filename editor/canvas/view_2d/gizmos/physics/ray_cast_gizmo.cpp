#include "editor/canvas/view_2d/gizmos/physics/ray_cast_gizmo.h"

#include "duality/nodes/2d/physics/ray_cast2d.h"
#include "editor/canvas/view_2d/gizmos/shape_geometry.h"

#include <cmath>

namespace {

float toFloat(fx12 v) { return float(v.raw()) / 4096.0f; }
fx12 toFx(float v) { return fx12::fromRaw(int32_t(std::lround(v * 4096.0f))); }
CanvasPoint target(const RayCast2D &ray) { return {toFloat(ray.targetPosition.x), toFloat(ray.targetPosition.y)}; }

} // namespace

void RayCastGizmo::draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const
{
    const RayCast2D *ray = node.as<RayCast2D>();
    if (!ray)
        return;
    const CanvasTransform t = CanvasTransform::of(*ray);
    const CanvasPoint from = canvas.screen({t.x, t.y}), to = canvas.screen(t.apply(target(*ray)));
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
    const RayCast2D *ray = node.as<RayCast2D>();
    if (!ray)
        return -1;
    return gizmo_style::onHandle(canvas.screen(CanvasTransform::of(*ray).apply(target(*ray))), mouse) ? 0 : -1;
}

void RayCastGizmo::begin(Node &node, int)
{
    if (RayCast2D *ray = node.as<RayCast2D>())
    {
        active_ = &node;
        start_ = target(*ray);
    }
}

void RayCastGizmo::drag(Node &node, int, CanvasPoint world, int grid)
{
    RayCast2D *ray = node.as<RayCast2D>();
    if (!ray || &node != active_)
        return;
    const CanvasTransform t = CanvasTransform::of(*ray);
    const CanvasPoint snapped{float(canvas_snap::toGrid(world.x, grid)), float(canvas_snap::toGrid(world.y, grid))};
    const CanvasPoint local = t.applyInverse(snapped);
    ray->targetPosition = {toFx(float(canvas_snap::toPixel(local.x))), toFx(float(canvas_snap::toPixel(local.y)))};
}

OrderedJson RayCastGizmo::finish(Node &node, std::string &label, std::string &)
{
    OrderedJson values = OrderedJson::object();
    RayCast2D *ray = node.as<RayCast2D>();
    if (!ray || &node != active_)
        return values;
    active_ = nullptr;
    const CanvasPoint now = target(*ray);
    if (now.x != start_.x || now.y != start_.y)
        values["targetPosition"] = shapePoint(now);
    label = "Move ray target";
    return values;
}

void RayCastGizmo::cancel(Node &node)
{
    if (RayCast2D *ray = node.as<RayCast2D>(); ray && &node == active_)
        ray->targetPosition = {toFx(start_.x), toFx(start_.y)};
    active_ = nullptr;
}
