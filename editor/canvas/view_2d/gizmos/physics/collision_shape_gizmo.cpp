#include "editor/canvas/view_2d/gizmos/physics/collision_shape_gizmo.h"

#include "duality/core/math/geometry/convex_polygon.h"
#include "duality/nodes/2d/physics/collision_object2d.h"

#include <algorithm>
#include <cmath>

namespace {

ImVec2 iv(CanvasPoint p) { return {p.x, p.y}; }

fx12 toFx(float v) { return fx12::fromRaw(int32_t(std::lround(v * 4096.0f))); }

// The larger of the transform's two axis lengths: how much a radius grows (the engine's rule).
float radiusScale(const CanvasTransform &t)
{
    return std::max(std::hypot(t.a, t.c), std::hypot(t.b, t.d));
}

// A world point snapped (to the grid when it's on), as a node-space point in whole pixels.
CanvasPoint snappedLocal(const CanvasTransform &t, CanvasPoint world, int grid)
{
    const CanvasPoint w{float(canvas_snap::toGrid(world.x, grid)), float(canvas_snap::toGrid(world.y, grid))};
    const CanvasPoint local = t.applyInverse(w);
    return {float(canvas_snap::toPixel(local.x)), float(canvas_snap::toPixel(local.y))};
}

void arrow(ImDrawList *draw, CanvasPoint from, CanvasPoint dir, float length, ImU32 colour)
{
    const CanvasPoint tip{from.x + dir.x * length, from.y + dir.y * length};
    draw->AddLine(iv(from), iv(tip), colour, 1.5f);
    const float h = 6;
    draw->AddTriangleFilled(iv(tip), {tip.x - dir.x * h - dir.y * h * 0.6f, tip.y - dir.y * h + dir.x * h * 0.6f},
                            {tip.x - dir.x * h + dir.y * h * 0.6f, tip.y - dir.y * h - dir.x * h * 0.6f}, colour);
}

// Into the live node; both node types name their shape's values alike.
template <class T>
void write(T &object, const ShapeParams &s)
{
    object.radius = toFx(s.radius);
    object.halfSize = {toFx(s.half.x), toFx(s.half.y)};
    object.height = toFx(s.height);
    if (s.kind == CollisionShape::Polygon && polygonProblem(s.polygon).empty())
    {
        Vector2 v[MAX_POLYGON_POINTS];
        for (size_t i = 0; i < s.polygon.size(); i++)
            v[i] = {toFx(s.polygon[i].x), toFx(s.polygon[i].y)};
        object.setPolygon(v, int(s.polygon.size()));
    }
}

} // namespace

std::vector<CanvasPoint> CollisionShapeGizmo::handles(const ShapeParams &s)
{
    switch (s.kind)
    {
    case CollisionShape::Circle:
        return {{s.radius, 0}};
    case CollisionShape::Rect:
        return {{s.half.x, 0}, {0, s.half.y}, {-s.half.x, 0}, {0, -s.half.y}, {s.half.x, s.half.y}};
    case CollisionShape::Capsule:
        return {{s.radius, 0}, {0, -s.height / 2}, {0, s.height / 2}};
    case CollisionShape::Polygon:
        return s.polygon;
    case CollisionShape::WorldBoundary:
        break;
    }
    return {};
}

void CollisionShapeGizmo::apply(Node2D &node, const ShapeParams &s)
{
    if (ShapeCast2D *cast = node.as<ShapeCast2D>())
        write(*cast, s);
    else if (CollisionObject2D *object = node.as<CollisionObject2D>())
        write(*object, s);
}

void CollisionShapeGizmo::draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const
{
    const Node2D *object = shapeOwner(node);
    if (!object)
        return;
    ImDrawList *draw = canvas.draw;
    const CanvasTransform t = CanvasTransform::of(*object);
    const ShapeParams shape = &node == active_ ? now_ : ShapeParams::of(*object);
    const bool invalid = &node == active_ && !problem_.empty();
    const ImU32 line = invalid ? gizmo_style::INVALID : selected ? gizmo_style::SHAPE : gizmo_style::faint(gizmo_style::SHAPE);
    const float thickness = selected ? 2.0f : 1.0f;
    const CanvasPoint centre = canvas.screen({t.x, t.y});
    CanvasPoint up{-t.b, -t.d}; // the node's (0, -1), turned
    const float upLength = std::hypot(up.x, up.y);
    if (upLength > 0)
        up = {up.x / upLength, up.y / upLength};

    if (shape.kind == CollisionShape::WorldBoundary)
    {
        // The line across the view, and an arrow toward its open side.
        const CanvasPoint along{-up.y, up.x};
        const float far = 100000;
        draw->AddLine({centre.x - along.x * far, centre.y - along.y * far}, {centre.x + along.x * far, centre.y + along.y * far},
                      line, thickness);
        arrow(draw, centre, up, 24, line);
        return;
    }

    const LocalShape local = localShape(shape);
    std::vector<ImVec2> pts;
    for (const CanvasPoint &p : local.points)
        pts.push_back(iv(canvas.screen(t.apply(p))));
    const float r = local.radius * radiusScale(t) * canvas.zoom();
    if (pts.size() == 1)
    {
        draw->AddCircleFilled(pts[0], r, gizmo_style::SHAPE_FILL, 48);
        draw->AddCircle(pts[0], r, line, 48, thickness);
    }
    else if (pts.size() == 2)
    {
        // A capsule: the two end circles and the sides between them.
        const float dx = pts[1].x - pts[0].x, dy = pts[1].y - pts[0].y, len = std::hypot(dx, dy);
        const float nx = len > 0 ? -dy / len * r : r, ny = len > 0 ? dx / len * r : 0;
        for (const ImVec2 &p : pts)
            draw->AddCircle(p, r, line, 48, thickness);
        draw->AddLine({pts[0].x + nx, pts[0].y + ny}, {pts[1].x + nx, pts[1].y + ny}, line, thickness);
        draw->AddLine({pts[0].x - nx, pts[0].y - ny}, {pts[1].x - nx, pts[1].y - ny}, line, thickness);
    }
    else if (pts.size() >= 3)
    {
        if (!invalid)
            draw->AddConvexPolyFilled(pts.data(), int(pts.size()), gizmo_style::SHAPE_FILL);
        draw->AddPolyline(pts.data(), int(pts.size()), line, ImDrawFlags_Closed, thickness);
    }
    if (const CollisionObject2D *solid = node.as<CollisionObject2D>(); solid && solid->oneWay)
        arrow(draw, centre, up, 20, line);

    if (!selected)
        return;
    const std::vector<CanvasPoint> hs = handles(shape);
    for (size_t i = 0; i < hs.size(); i++)
        gizmo_style::drawHandle(draw, canvas.screen(t.apply(hs[i])), hoveredHandle == int(i));
    if (shape.kind == CollisionShape::Polygon && shape.polygon.size() >= 2)
        for (size_t i = 0; i < shape.polygon.size(); i++)
        {
            const CanvasPoint a = shape.polygon[i], b = shape.polygon[(i + 1) % shape.polygon.size()];
            gizmo_style::drawHandle(draw, canvas.screen(t.apply({(a.x + b.x) / 2, (a.y + b.y) / 2})),
                                    hoveredHandle == EDGE_HANDLES + int(i), true);
        }
}

bool CollisionShapeGizmo::contains(const Node &node, CanvasPoint world) const
{
    const Node2D *object = shapeOwner(node);
    if (!object)
        return false;
    const CanvasTransform t = CanvasTransform::of(*object);
    LocalShape local = localShape(ShapeParams::of(*object));
    const float scale = radiusScale(t);
    // The radius in node space (the engine grows it by the larger scale; close enough to pick).
    const float lengthX = std::hypot(t.a, t.c);
    if (lengthX > 0)
        local.radius = local.radius * scale / lengthX;
    return shapeContains(local, t.applyInverse(world));
}

bool CollisionShapeGizmo::bounds(const Node &node, CanvasPoint &min, CanvasPoint &max) const
{
    const Node2D *object = shapeOwner(node);
    if (!object)
        return false;
    const CanvasTransform t = CanvasTransform::of(*object);
    const LocalShape local = localShape(ShapeParams::of(*object));
    if (local.points.empty())
        return false;
    const float r = local.radius * radiusScale(t);
    min = {1e9f, 1e9f};
    max = {-1e9f, -1e9f};
    for (const CanvasPoint &p : local.points)
    {
        const CanvasPoint w = t.apply(p);
        min = {std::min(min.x, w.x - r), std::min(min.y, w.y - r)};
        max = {std::max(max.x, w.x + r), std::max(max.y, w.y + r)};
    }
    return true;
}

int CollisionShapeGizmo::handleAt(const GizmoCanvas &canvas, const Node &node, CanvasPoint mouse) const
{
    const Node2D *object = shapeOwner(node);
    if (!object)
        return -1;
    const CanvasTransform t = CanvasTransform::of(*object);
    const ShapeParams shape = ShapeParams::of(*object);
    const std::vector<CanvasPoint> hs = handles(shape);
    for (size_t i = 0; i < hs.size(); i++)
        if (gizmo_style::onHandle(canvas.screen(t.apply(hs[i])), mouse))
            return int(i);
    if (shape.kind == CollisionShape::Polygon && shape.polygon.size() >= 2)
        for (size_t i = 0; i < shape.polygon.size(); i++)
        {
            const CanvasPoint a = shape.polygon[i], b = shape.polygon[(i + 1) % shape.polygon.size()];
            if (gizmo_style::onHandle(canvas.screen(t.apply({(a.x + b.x) / 2, (a.y + b.y) / 2})), mouse))
                return EDGE_HANDLES + int(i);
        }
    return -1;
}

void CollisionShapeGizmo::begin(Node &node, int handle)
{
    Node2D *object = const_cast<Node2D *>(shapeOwner(node));
    if (!object)
        return;
    active_ = &node;
    start_ = now_ = ShapeParams::of(*object);
    problem_.clear();
    point_ = -1;
    if (now_.kind != CollisionShape::Polygon)
        return;
    if (handle >= EDGE_HANDLES)
    {
        // A new point in the edge's middle, then dragged.
        const size_t i = size_t(handle - EDGE_HANDLES), n = now_.polygon.size();
        const CanvasPoint a = now_.polygon[i], b = now_.polygon[(i + 1) % n];
        now_.polygon.insert(now_.polygon.begin() + long(i + 1),
                            {float(canvas_snap::toPixel((a.x + b.x) / 2)), float(canvas_snap::toPixel((a.y + b.y) / 2))});
        point_ = int(i + 1);
        problem_ = polygonProblem(now_.polygon);
    }
    else
        point_ = handle;
}

void CollisionShapeGizmo::drag(Node &node, int handle, CanvasPoint world, int grid)
{
    Node2D *object = const_cast<Node2D *>(shapeOwner(node));
    if (!object || &node != active_)
        return;
    const CanvasTransform t = CanvasTransform::of(*object);
    const CanvasPoint local = snappedLocal(t, world, grid);
    const CanvasPoint exact = t.applyInverse(world);
    switch (now_.kind)
    {
    case CollisionShape::Circle:
        now_.radius = std::max(1.0f, float(canvas_snap::toPixel(std::hypot(exact.x, exact.y))));
        break;
    case CollisionShape::Rect:
        if (handle == 0 || handle == 2 || handle == 4)
            now_.half.x = std::max(1.0f, std::abs(local.x));
        if (handle == 1 || handle == 3 || handle == 4)
            now_.half.y = std::max(1.0f, std::abs(local.y));
        break;
    case CollisionShape::Capsule:
        if (handle == 0)
            now_.radius = std::max(1.0f, float(canvas_snap::toPixel(std::abs(exact.x))));
        else
            now_.height = std::max(now_.radius * 2, float(canvas_snap::toPixel(std::abs(exact.y) * 2)));
        break;
    case CollisionShape::Polygon:
        if (point_ >= 0 && point_ < int(now_.polygon.size()))
        {
            now_.polygon[size_t(point_)] = local;
            problem_ = polygonProblem(now_.polygon);
        }
        break;
    case CollisionShape::WorldBoundary:
        break;
    }
    apply(*object, now_);
}

OrderedJson CollisionShapeGizmo::finish(Node &node, std::string &label, std::string &problem)
{
    OrderedJson values = OrderedJson::object();
    Node2D *object = const_cast<Node2D *>(shapeOwner(node));
    if (!object || &node != active_)
        return values;
    active_ = nullptr;
    if (!problem_.empty())
    {
        problem = "Not changed: " + problem_;
        apply(*object, start_);
        return values;
    }
    if (now_.radius != start_.radius)
        values["radius"] = shapeNumber(now_.radius);
    if (now_.half.x != start_.half.x || now_.half.y != start_.half.y)
        values["halfSize"] = shapePoint(now_.half);
    if (now_.height != start_.height)
        values["height"] = shapeNumber(now_.height);
    bool samePolygon = now_.polygon.size() == start_.polygon.size();
    for (size_t i = 0; samePolygon && i < now_.polygon.size(); i++)
        samePolygon = now_.polygon[i].x == start_.polygon[i].x && now_.polygon[i].y == start_.polygon[i].y;
    if (!samePolygon)
        values["polygon"] = shapePoints(now_.polygon);
    label = now_.polygon.size() > start_.polygon.size() ? "Add point" : now_.kind == CollisionShape::Polygon ? "Move point" : "Resize shape";
    return values;
}

void CollisionShapeGizmo::cancel(Node &node)
{
    if (Node2D *object = const_cast<Node2D *>(shapeOwner(node)); object && &node == active_)
        apply(*object, start_);
    active_ = nullptr;
    problem_.clear();
}

GizmoEdit CollisionShapeGizmo::addAt(const Node &node, CanvasPoint world) const
{
    GizmoEdit edit;
    const Node2D *object = shapeOwner(node);
    if (!object || ShapeParams::of(*object).kind != CollisionShape::Polygon)
        return edit;
    edit.handled = true;
    const CanvasTransform t = CanvasTransform::of(*object);
    std::vector<CanvasPoint> points = ShapeParams::of(*object).polygon;
    const CanvasPoint local = snappedLocal(t, world, 0);
    points.insert(points.begin() + polygonInsertIndex(points, local), local);
    edit.problem = polygonProblem(points);
    if (edit.problem.empty())
    {
        edit.values = OrderedJson::object();
        edit.values["polygon"] = shapePoints(points);
        edit.label = "Add point";
    }
    else
        edit.problem = "Not added: " + edit.problem;
    return edit;
}

GizmoEdit CollisionShapeGizmo::removeHandle(const Node &node, int handle) const
{
    GizmoEdit edit;
    const Node2D *object = shapeOwner(node);
    const ShapeParams shape = object ? ShapeParams::of(*object) : ShapeParams{};
    if (shape.kind != CollisionShape::Polygon || handle < 0 || handle >= int(shape.polygon.size()))
        return edit;
    edit.handled = true;
    std::vector<CanvasPoint> points = shape.polygon;
    if (points.size() <= 3)
    {
        edit.problem = "Not removed: a polygon needs at least 3 points";
        return edit;
    }
    points.erase(points.begin() + handle);
    edit.values = OrderedJson::object();
    edit.values["polygon"] = shapePoints(points);
    edit.label = "Remove point";
    return edit;
}
