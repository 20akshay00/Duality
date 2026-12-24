#include "editor/canvas/view_2d/gizmos/shape_geometry.h"

#include "duality/core/math/geometry/convex_polygon.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

float toFloat(fx12 v) { return float(v.raw()) / 4096.0f; }

float cross(CanvasPoint o, CanvasPoint a, CanvasPoint b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); }

// The distance from p to the segment a..b.
float segmentDistance(CanvasPoint p, CanvasPoint a, CanvasPoint b)
{
    const float dx = b.x - a.x, dy = b.y - a.y, len2 = dx * dx + dy * dy;
    float t = len2 > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2 : 0;
    t = std::clamp(t, 0.0f, 1.0f);
    return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
}

// Both node types name their shape's values alike.
template <class T>
ShapeParams read(const T &object)
{
    ShapeParams s;
    s.kind = object.shape;
    s.radius = toFloat(object.radius);
    s.half = {toFloat(object.halfSize.x), toFloat(object.halfSize.y)};
    s.height = toFloat(object.height);
    for (int i = 0; i < object.polygonCount(); i++)
        s.polygon.push_back({toFloat(object.polygon()[i].x), toFloat(object.polygon()[i].y)});
    return s;
}

} // namespace

const Node2D *shapeOwner(const Node &node)
{
    if (const CollisionObject2D *object = node.as<CollisionObject2D>())
        return object;
    return node.as<ShapeCast2D>();
}

ShapeParams ShapeParams::of(const Node2D &node)
{
    if (const ShapeCast2D *cast = node.as<ShapeCast2D>())
        return read(*cast);
    const CollisionObject2D *object = node.as<CollisionObject2D>();
    return object ? read(*object) : ShapeParams{};
}

LocalShape localShape(const ShapeParams &shape)
{
    LocalShape out;
    switch (shape.kind)
    {
    case CollisionShape::Circle:
        out.points = {{0, 0}};
        out.radius = shape.radius;
        break;
    case CollisionShape::Rect:
        out.points = {{-shape.half.x, -shape.half.y}, {shape.half.x, -shape.half.y}, {shape.half.x, shape.half.y},
                      {-shape.half.x, shape.half.y}};
        break;
    case CollisionShape::Capsule:
    {
        const float reach = std::max(0.0f, shape.height / 2 - shape.radius); // as the engine: centre to each end's circle
        out.points = {{0, -reach}};
        if (reach > 0)
            out.points.push_back({0, reach});
        out.radius = shape.radius;
        break;
    }
    case CollisionShape::Polygon:
        out.points = shape.polygon;
        break;
    case CollisionShape::WorldBoundary:
        break;
    }
    return out;
}

bool shapeContains(const LocalShape &shape, CanvasPoint p)
{
    const std::vector<CanvasPoint> &pts = shape.points;
    const size_t n = pts.size();
    if (n == 0)
        return false;
    // Within the radius of an edge (or of the single point)?
    for (size_t i = 0; i < n; i++)
        if (segmentDistance(p, pts[i], pts[(i + 1) % n]) <= shape.radius)
            return true;
    if (n < 3)
        return false;
    // Inside the polygon: on the same side of every edge.
    bool positive = false, negative = false;
    for (size_t i = 0; i < n; i++)
    {
        const float c = cross(pts[i], pts[(i + 1) % n], p);
        positive |= c > 0;
        negative |= c < 0;
    }
    return !(positive && negative);
}

std::string polygonProblem(const std::vector<CanvasPoint> &points)
{
    if (points.empty())
        return "a polygon needs points";
    if (int(points.size()) > MAX_POLYGON_POINTS)
        return "a polygon has at most " + std::to_string(MAX_POLYGON_POINTS) + " points";
    Vector2 v[MAX_POLYGON_POINTS];
    for (size_t i = 0; i < points.size(); i++)
        v[i] = {fx12::fromRaw(int32_t(std::lround(points[i].x * 4096))), fx12::fromRaw(int32_t(std::lround(points[i].y * 4096)))};
    if (!orientPolygon(v, int(points.size())))
        return "the polygon must be convex, with no point repeated";
    return "";
}

int polygonInsertIndex(const std::vector<CanvasPoint> &points, CanvasPoint p)
{
    const size_t n = points.size();
    if (n < 3)
        return int(n);
    size_t best = 0;
    float bestDistance = std::numeric_limits<float>::max();
    for (size_t i = 0; i < n; i++)
    {
        const float d = segmentDistance(p, points[i], points[(i + 1) % n]);
        if (d < bestDistance)
        {
            bestDistance = d;
            best = i;
        }
    }
    return int(best + 1);
}

OrderedJson shapeNumber(float v)
{
    const double raw = std::round(double(v) * 4096.0) / 4096.0;
    if (raw == std::floor(raw))
        return int(raw);
    return std::round(raw * 10000.0) / 10000.0;
}

OrderedJson shapePoint(CanvasPoint p) { return OrderedJson::array({shapeNumber(p.x), shapeNumber(p.y)}); }

OrderedJson shapePoints(const std::vector<CanvasPoint> &points)
{
    OrderedJson out = OrderedJson::array();
    for (const CanvasPoint &p : points)
        out.push_back(shapePoint(p));
    return out;
}
