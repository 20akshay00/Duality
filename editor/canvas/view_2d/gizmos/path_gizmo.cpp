#include "editor/canvas/view_2d/gizmos/path_gizmo.h"

#include "duality/nodes/2d/paths/path2d.h"
#include "editor/canvas/view_2d/gizmos/shape_geometry.h"

#include <algorithm>
#include <cmath>

namespace {

float toFloat(fx12 v) { return float(v.raw()) / 4096.0f; }
fx12 toFx(float v) { return fx12::fromRaw(int32_t(std::lround(v * 4096.0f))); }
CanvasPoint point(Vector2 v) { return {toFloat(v.x), toFloat(v.y)}; }
Vector2 vector(CanvasPoint p) { return {toFx(p.x), toFx(p.y)}; }
bool isZero(CanvasPoint p) { return p.x == 0 && p.y == 0; }
CanvasPoint plus(CanvasPoint a, CanvasPoint b) { return {a.x + b.x, a.y + b.y}; }
CanvasPoint minus(CanvasPoint a, CanvasPoint b) { return {a.x - b.x, a.y - b.y}; }

std::vector<CanvasPoint> pointsOf(PointList list)
{
    std::vector<CanvasPoint> out;
    for (int i = 0; i < list.count; i++)
        out.push_back(point(list.points[i]));
    return out;
}

// The curve's sampled points in world pixels.
std::vector<CanvasPoint> worldSamples(const Path2D &path)
{
    const CanvasTransform t = CanvasTransform::of(path);
    const Path2D::Curve &curve = path.curve();
    std::vector<CanvasPoint> out;
    for (int i = 0; i < curve.count(); i++)
        out.push_back(t.apply(point(curve.at(i))));
    return out;
}

// Writes points and handles (node space) into the live node.
void apply(Path2D &path, const std::vector<CanvasPoint> &points, const std::vector<CanvasPoint> &ins,
           const std::vector<CanvasPoint> &outs)
{
    Vector2 p[Path2D::MAX_POINTS], in[Path2D::MAX_POINTS], out[Path2D::MAX_POINTS];
    const int n = std::min(int(points.size()), Path2D::MAX_POINTS);
    for (int i = 0; i < n; i++)
    {
        p[i] = vector(points[i]);
        in[i] = i < int(ins.size()) ? vector(ins[i]) : Vector2{};
        out[i] = i < int(outs.size()) ? vector(outs[i]) : Vector2{};
    }
    path.setPoints({p, n});
    path.setInHandles({in, n});
    path.setOutHandles({out, n});
}

// The three properties as the scene file writes them.
OrderedJson values(const std::vector<CanvasPoint> &points, const std::vector<CanvasPoint> &ins,
                   const std::vector<CanvasPoint> &outs)
{
    OrderedJson v = OrderedJson::object();
    v["points"] = shapePoints(points);
    v["inHandles"] = shapePoints(ins);
    v["outHandles"] = shapePoints(outs);
    return v;
}

float distanceToSegment(CanvasPoint p, CanvasPoint a, CanvasPoint b)
{
    const float dx = b.x - a.x, dy = b.y - a.y, len2 = dx * dx + dy * dy;
    float t = len2 > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2 : 0;
    t = std::clamp(t, 0.0f, 1.0f);
    return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
}

} // namespace

void PathGizmo::draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const
{
    const Path2D *path = node.as<Path2D>();
    if (!path)
        return;
    const ImU32 c = selected ? gizmo_style::PATH : gizmo_style::faint(gizmo_style::PATH);
    const std::vector<CanvasPoint> samples = worldSamples(*path);
    for (size_t i = 0; i + 1 < samples.size(); i++)
    {
        const CanvasPoint a = canvas.screen(samples[i]), b = canvas.screen(samples[i + 1]);
        canvas.draw->AddLine({a.x, a.y}, {b.x, b.y}, c, selected ? 2.0f : 1.0f);
    }
    if (!selected)
        return;
    const CanvasTransform t = CanvasTransform::of(*path);
    const std::vector<CanvasPoint> points = pointsOf(path->points()), ins = pointsOf(path->inHandles()),
                                   outs = pointsOf(path->outHandles());
    for (size_t i = 0; i < points.size(); i++)
    {
        const CanvasPoint at = canvas.screen(t.apply(points[i]));
        for (int side = 0; side < 2; side++)
        {
            const CanvasPoint h = side == 0 ? ins[i] : outs[i];
            if (isZero(h))
                continue;
            const CanvasPoint end = canvas.screen(t.apply(plus(points[i], h)));
            canvas.draw->AddLine({at.x, at.y}, {end.x, end.y}, gizmo_style::faint(gizmo_style::HANDLE), 1.0f);
            const int handle = side == 0 ? inHandle(int(i)) : outHandle(int(i));
            gizmo_style::drawHandle(canvas.draw, end, hoveredHandle == handle, true);
        }
        gizmo_style::drawHandle(canvas.draw, at, hoveredHandle == pointHandle(int(i)));
    }
}

bool PathGizmo::contains(const Node &node, CanvasPoint world) const
{
    const Path2D *path = node.as<Path2D>();
    if (!path)
        return false;
    const std::vector<CanvasPoint> samples = worldSamples(*path);
    for (size_t i = 0; i + 1 < samples.size(); i++)
        if (distanceToSegment(world, samples[i], samples[i + 1]) <= 3)
            return true;
    return false;
}

bool PathGizmo::bounds(const Node &node, CanvasPoint &min, CanvasPoint &max) const
{
    const Path2D *path = node.as<Path2D>();
    if (!path)
        return false;
    const std::vector<CanvasPoint> samples = worldSamples(*path);
    if (samples.empty())
        return false;
    min = max = samples[0];
    for (const CanvasPoint &p : samples)
    {
        min = {std::min(min.x, p.x), std::min(min.y, p.y)};
        max = {std::max(max.x, p.x), std::max(max.y, p.y)};
    }
    return true;
}

int PathGizmo::handleAt(const GizmoCanvas &canvas, const Node &node, CanvasPoint mouse) const
{
    const Path2D *path = node.as<Path2D>();
    if (!path)
        return -1;
    const CanvasTransform t = CanvasTransform::of(*path);
    const std::vector<CanvasPoint> points = pointsOf(path->points()), ins = pointsOf(path->inHandles()),
                                   outs = pointsOf(path->outHandles());
    const bool shift = ImGui::GetIO().KeyShift;
    // Handles first: one that has been pulled out sits apart from its point.
    if (!shift)
        for (size_t i = 0; i < points.size(); i++)
        {
            if (!isZero(outs[i]) && gizmo_style::onHandle(canvas.screen(t.apply(plus(points[i], outs[i]))), mouse))
                return outHandle(int(i));
            if (!isZero(ins[i]) && gizmo_style::onHandle(canvas.screen(t.apply(plus(points[i], ins[i]))), mouse))
                return inHandle(int(i));
        }
    for (size_t i = 0; i < points.size(); i++)
        if (gizmo_style::onHandle(canvas.screen(t.apply(points[i])), mouse))
            return shift ? outHandle(int(i)) : pointHandle(int(i)); // Shift: pull its handles out
    return -1;
}

void PathGizmo::begin(Node &node, int)
{
    if (const Path2D *path = node.as<Path2D>())
    {
        active_ = &node;
        start_ = {pointsOf(path->points()), pointsOf(path->inHandles()), pointsOf(path->outHandles())};
        mirror_ = ImGui::GetIO().KeyShift;
    }
}

void PathGizmo::drag(Node &node, int handle, CanvasPoint world, int grid)
{
    Path2D *path = node.as<Path2D>();
    if (!path || &node != active_ || handle < 0 || handle / 3 >= int(start_.points.size()))
        return;
    const CanvasTransform t = CanvasTransform::of(*path);
    const CanvasPoint w{float(canvas_snap::toGrid(world.x, grid)), float(canvas_snap::toGrid(world.y, grid))};
    const CanvasPoint local = t.applyInverse(w);
    const CanvasPoint snapped{float(canvas_snap::toPixel(local.x)), float(canvas_snap::toPixel(local.y))};
    Snapshot now = start_;
    const int i = handle / 3;
    if (handle % 3 == 0)
        now.points[i] = snapped;
    else
    {
        const CanvasPoint offset = minus(snapped, now.points[i]);
        (handle % 3 == 1 ? now.ins : now.outs)[i] = offset;
        if (mirror_)
            (handle % 3 == 1 ? now.outs : now.ins)[i] = {-offset.x, -offset.y};
    }
    apply(*path, now.points, now.ins, now.outs);
}

OrderedJson PathGizmo::finish(Node &node, std::string &label, std::string &)
{
    Path2D *path = node.as<Path2D>();
    if (!path || &node != active_)
        return OrderedJson::object();
    active_ = nullptr;
    const std::vector<CanvasPoint> points = pointsOf(path->points()), ins = pointsOf(path->inHandles()),
                                   outs = pointsOf(path->outHandles());
    auto same = [](const std::vector<CanvasPoint> &a, const std::vector<CanvasPoint> &b) {
        if (a.size() != b.size())
            return false;
        for (size_t i = 0; i < a.size(); i++)
            if (a[i].x != b[i].x || a[i].y != b[i].y)
                return false;
        return true;
    };
    if (same(points, start_.points) && same(ins, start_.ins) && same(outs, start_.outs))
        return OrderedJson::object();
    label = same(points, start_.points) ? "Move path handle" : "Move path point";
    return values(points, ins, outs);
}

void PathGizmo::cancel(Node &node)
{
    if (Path2D *path = node.as<Path2D>(); path && &node == active_)
        apply(*path, start_.points, start_.ins, start_.outs);
    active_ = nullptr;
}

GizmoEdit PathGizmo::addAt(const Node &node, CanvasPoint world) const
{
    GizmoEdit edit;
    const Path2D *path = node.as<Path2D>();
    if (!path)
        return edit;
    edit.handled = true;
    std::vector<CanvasPoint> points = pointsOf(path->points()), ins = pointsOf(path->inHandles()),
                             outs = pointsOf(path->outHandles());
    if (int(points.size()) >= Path2D::MAX_POINTS)
    {
        edit.problem = "Not added: a path holds at most " + std::to_string(Path2D::MAX_POINTS) + " points";
        return edit;
    }
    const CanvasPoint local = CanvasTransform::of(*path).applyInverse(world);
    points.push_back({float(canvas_snap::toPixel(local.x)), float(canvas_snap::toPixel(local.y))});
    ins.push_back({});
    outs.push_back({});
    edit.values = values(points, ins, outs);
    edit.label = "Add path point";
    return edit;
}

GizmoEdit PathGizmo::removeHandle(const Node &node, int handle) const
{
    GizmoEdit edit;
    const Path2D *path = node.as<Path2D>();
    if (!path || handle < 0 || handle / 3 >= path->pointCount())
        return edit;
    edit.handled = true;
    std::vector<CanvasPoint> points = pointsOf(path->points()), ins = pointsOf(path->inHandles()),
                             outs = pointsOf(path->outHandles());
    const int i = handle / 3;
    if (handle % 3 == 0)
    {
        points.erase(points.begin() + i);
        ins.erase(ins.begin() + i);
        outs.erase(outs.begin() + i);
        edit.label = "Remove path point";
    }
    else
    {
        (handle % 3 == 1 ? ins : outs)[i] = {};
        edit.label = "Remove path handle";
    }
    edit.values = values(points, ins, outs);
    return edit;
}
