#include "editor/canvas/view_2d/gizmos/physics/shape_cast_gizmo.h"

#include "duality/nodes/2d/physics/shape_cast2d.h"

#include <algorithm>
#include <cmath>

void ShapeCastGizmo::draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const
{
    const ShapeCast2D *cast = node.as<ShapeCast2D>();
    if (!cast)
        return;
    // The shape where the cast ends: the same outline, moved by the target.
    const CanvasTransform t = CanvasTransform::of(*cast);
    const CanvasPoint target{float(cast->targetPosition.x.raw()) / 4096.0f, float(cast->targetPosition.y.raw()) / 4096.0f};
    const LocalShape local = localShape(ShapeParams::of(*cast));
    const ImU32 colour = selected ? gizmo_style::RAY : gizmo_style::faint(gizmo_style::RAY);
    const float r = local.radius * std::max(std::hypot(t.a, t.c), std::hypot(t.b, t.d)) * canvas.zoom();
    std::vector<ImVec2> points;
    for (const CanvasPoint &p : local.points)
    {
        const CanvasPoint s = canvas.screen(t.apply({p.x + target.x, p.y + target.y}));
        points.push_back({s.x, s.y});
    }
    if (r > 0)
        for (const ImVec2 &p : points)
            canvas.draw->AddCircle(p, r, colour, 48);
    if (points.size() == 2)
    {
        const float dx = points[1].x - points[0].x, dy = points[1].y - points[0].y, length = std::hypot(dx, dy);
        const float nx = length > 0 ? -dy / length * r : r, ny = length > 0 ? dx / length * r : 0;
        for (const float side : {-1.0f, 1.0f})
            canvas.draw->AddLine({points[0].x + nx * side, points[0].y + ny * side},
                                 {points[1].x + nx * side, points[1].y + ny * side}, colour);
    }
    else if (points.size() >= 3)
        canvas.draw->AddPolyline(points.data(), int(points.size()), colour, ImDrawFlags_Closed, 1.0f);

    shape_.draw(canvas, node, selected, hoveredHandle);
    target_.draw(canvas, node, selected, hoveredHandle == TARGET_HANDLE ? 0 : -1);
}

bool ShapeCastGizmo::contains(const Node &node, CanvasPoint world) const { return shape_.contains(node, world); }

bool ShapeCastGizmo::bounds(const Node &node, CanvasPoint &min, CanvasPoint &max) const
{
    return shape_.bounds(node, min, max);
}

int ShapeCastGizmo::handleAt(const GizmoCanvas &canvas, const Node &node, CanvasPoint mouse) const
{
    return target_.handleAt(canvas, node, mouse) == 0 ? TARGET_HANDLE : shape_.handleAt(canvas, node, mouse);
}

void ShapeCastGizmo::begin(Node &node, int handle)
{
    draggingTarget_ = handle == TARGET_HANDLE;
    draggingTarget_ ? target_.begin(node, 0) : shape_.begin(node, handle);
}

void ShapeCastGizmo::drag(Node &node, int handle, CanvasPoint world, int grid)
{
    draggingTarget_ ? target_.drag(node, 0, world, grid) : shape_.drag(node, handle, world, grid);
}

OrderedJson ShapeCastGizmo::finish(Node &node, std::string &label, std::string &problem)
{
    return draggingTarget_ ? target_.finish(node, label, problem) : shape_.finish(node, label, problem);
}

void ShapeCastGizmo::cancel(Node &node) { draggingTarget_ ? target_.cancel(node) : shape_.cancel(node); }

GizmoEdit ShapeCastGizmo::addAt(const Node &node, CanvasPoint world) const { return shape_.addAt(node, world); }

GizmoEdit ShapeCastGizmo::removeHandle(const Node &node, int handle) const { return shape_.removeHandle(node, handle); }
