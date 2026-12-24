#include "duality/core/math/scalar/intrinsics.h"
DL_ARM_FILE // the overlap tests: 64-bit squares

#include "duality/nodes/2d/physics/collision_object2d.h"

#include "duality/core/assert.h"
#include "duality/core/math/geometry/point_cast.h"
#include "duality/core/math/scalar/scalar.h"
#include "duality/nodes/servers/physics_server.h"
#include "duality/nodes/tree/scene_tree.h"

#include <algorithm>
#include <cstdint>

DL_TYPE(CollisionObject2D,
        DL_FIELD(shape),
        DL_FIELD(radius),
        DL_FIELD(halfSize),
        DL_FIELD(height),
        DL_FIELD(layer),
        DL_FIELD(mask),
        DL_FIELD(oneWay),
        DL_ACCESSOR(polygon, polygonPoints, setPolygonPoints));

// --- Shapes -----------------------------------------------------------------------------

int CollisionObject2D::storePolygon(const Node2D &node, const Vector2 *points, int count,
                                    Vector2 (&out)[MAX_POLYGON_POINTS])
{
    DL_ASSERT(count >= 0 && count <= MAX_POLYGON_POINTS, "'%s': a polygon of %d points (at most %d)", node.name(),
              count, MAX_POLYGON_POINTS);
    for (int i = 0; i < count; i++)
        out[i] = points[i];
    DL_ASSERT(count == 0 || orientPolygon(out, count), "'%s': the polygon isn't convex (or repeats a point)",
              node.name());
    return count;
}

void CollisionObject2D::setPolygon(const Vector2 *points, int count)
{
    polygonCount_ = uint8_t(storePolygon(*this, points, count, polygon_));
}

CollisionObject2D::WorldShape CollisionObject2D::computeWorldShape() const
{
    return worldShapeOf(*this, {shape, radius, halfSize, height, polygon_, polygonCount_, oneWay});
}

CollisionObject2D::WorldShape CollisionObject2D::worldShapeOf(const Node2D &node, const ShapeSettings &settings)
{
    const auto &[shape, radius, halfSize, height, polygon, polygonCount, oneWay] = settings;
    // Scale: this node's and its Node2D ancestors'.
    Vector2 s = node.scale;
    for (const Node *n = node.parent(); n; n = n->parent())
        if (const Node2D *n2 = n->as<Node2D>(); n2 && n2->scale != Vector2{1, 1}) // (times 1: no change)
            s = {s.x * n2->scale.x, s.y * n2->scale.y};
    s = {abs(s.x), abs(s.y)};

    const Transform2D global = node.transformUnder(node.parentTransform());
    const bool turned = global.b != 0 || global.c != 0;
    WorldShape w;
    w.centre = global.origin; // (= globalPosition() after propagate())
    w.radius = radius * std::max(s.x, s.y);
    w.half = {halfSize.x * s.x, halfSize.y * s.y};
    // Unturned, the basis's (0, -1) is straight up or down: no square root and division.
    w.up = global.b == 0 && global.d != 0 ? Vector2{0, global.d > 0 ? -1 : 1} : global.applyBasis({0, -1}).normalized();
    w.oneWay = oneWay;

    // The shapes with an outline: points through the whole transform.
    auto put = [&](Vector2 local) { w.points[w.pointCount++] = global * local; };
    if (shape == CollisionShape::Rect && turned)
    {
        put({-halfSize.x, -halfSize.y});
        put({halfSize.x, -halfSize.y});
        put({halfSize.x, halfSize.y});
        put({-halfSize.x, halfSize.y});
    }
    else if (shape == CollisionShape::Capsule)
    {
        const fx12 reach = std::max(fx12(0), height / 2 - radius); // centre to each end's circle
        put({0, -reach});
        if (reach > 0)
            put({0, reach});
    }
    else if (shape == CollisionShape::Polygon)
    {
        DL_ASSERT(polygonCount > 0, "'%s': a Polygon shape with no points (setPolygon)", node.name());
        for (int i = 0; i < polygonCount; i++)
            put(polygon[i]);
        w.radius = 0;
    }
    if (w.pointCount)
        orientPolygon(w.points, w.pointCount); // a mirrored transform reverses the order
    return w;
}

int CollisionObject2D::outline(const WorldShape &w, CollisionShape kind, Vector2 *points, fx12 &radius)
{
    if (w.pointCount)
    {
        for (int i = 0; i < w.pointCount; i++)
            points[i] = w.points[i];
        radius = kind == CollisionShape::Rect || kind == CollisionShape::Polygon ? fx12(0) : w.radius;
        return w.pointCount;
    }
    if (kind == CollisionShape::Rect)
    {
        radius = 0;
        points[0] = w.centre + Vector2{-w.half.x, -w.half.y};
        points[1] = w.centre + Vector2{w.half.x, -w.half.y};
        points[2] = w.centre + Vector2{w.half.x, w.half.y};
        points[3] = w.centre + Vector2{-w.half.x, w.half.y};
        return 4;
    }
    radius = w.radius;
    points[0] = w.centre;
    return 1;
}

Vector2 CollisionObject2D::boundsHalf(const WorldShape &w, CollisionShape kind)
{
    if (!w.pointCount)
        return kind == CollisionShape::Rect ? w.half : Vector2{w.radius, w.radius};
    Vector2 h;
    for (int i = 0; i < w.pointCount; i++)
        h = {std::max(h.x, abs(w.points[i].x - w.centre.x)), std::max(h.y, abs(w.points[i].y - w.centre.y))};
    const fx12 r = kind == CollisionShape::Capsule ? w.radius : fx12(0);
    return h + Vector2{r, r};
}

// Touching edges don't count as overlapping (strict comparisons). Squares and sums
// of squares in 64 bits: a distance of 300 px is 300 * 4096 in fx12, and its square
// (24 fraction bits) needs about 41 bits.
fx12 CollisionObject2D::extentAlong(const WorldShape &w, CollisionShape kind, Vector2 n)
{
    if (kind == CollisionShape::WorldBoundary)
        return 0;
    if (w.pointCount)
    {
        fx12 most = n.dot(w.points[0] - w.centre);
        for (int i = 1; i < w.pointCount; i++)
            most = std::max(most, n.dot(w.points[i] - w.centre));
        return most + (kind == CollisionShape::Capsule ? w.radius : fx12(0));
    }
    if (kind == CollisionShape::Circle)
        return w.radius;
    return abs(n.x) * w.half.x + abs(n.y) * w.half.y;
}

bool CollisionObject2D::test(const WorldShape &a, CollisionShape shapeA, const WorldShape &b, CollisionShape shapeB)
{
    // A world boundary: is the other shape across the line?
    if (shapeA == CollisionShape::WorldBoundary || shapeB == CollisionShape::WorldBoundary)
    {
        if (shapeA == shapeB)
            return false; // two boundaries never collide (as in Godot)
        const WorldShape &line = shapeA == CollisionShape::WorldBoundary ? a : b;
        const WorldShape &other = shapeA == CollisionShape::WorldBoundary ? b : a;
        const CollisionShape kind = shapeA == CollisionShape::WorldBoundary ? shapeB : shapeA;
        return halfPlaneGap(other.centre, extentAlong(other, kind, line.up), {line.centre, line.up}) < 0;
    }

    // Outlines (polygons, capsules, rotated rectangles): B's centre strictly inside A
    // grown by B (point_cast.h).
    if (a.pointCount || b.pointCount)
    {
        Vector2 pa[MAX_POLYGON_POINTS], pb[MAX_POLYGON_POINTS], sum[MAX_SUM_POINTS];
        fx12 ra, rb;
        const int na = outline(a, shapeA, pa, ra), nb = outline(b, shapeB, pb, rb);
        for (int i = 0; i < nb; i++)
            pb[i] = b.centre - pb[i]; // B relative to its centre, negated (still convex, same sense)
        const int n = minkowskiSum(pa, na, pb, nb, sum);
        return polygonContains(b.centre, sum, n, ra + rb);
    }

    int64_t dx = int64_t(a.centre.x.raw()) - b.centre.x.raw();
    int64_t dy = int64_t(a.centre.y.raw()) - b.centre.y.raw();

    if (shapeA == CollisionShape::Circle && shapeB == CollisionShape::Circle)
        return squared(dx) + squared(dy) < squared(int64_t(a.radius.raw()) + b.radius.raw());

    if (shapeA == CollisionShape::Rect && shapeB == CollisionShape::Rect)
        return (dx < 0 ? -dx : dx) < int64_t(a.half.x.raw()) + b.half.x.raw() &&
               (dy < 0 ? -dy : dy) < int64_t(a.half.y.raw()) + b.half.y.raw();

    // Circle and rectangle: the rectangle's point nearest the circle's centre.
    const WorldShape &c = shapeA == CollisionShape::Circle ? a : b;
    const WorldShape &r = shapeA == CollisionShape::Circle ? b : a;
    int64_t cx = c.centre.x.raw(), cy = c.centre.y.raw();
    int64_t px = std::clamp(cx, int64_t(r.centre.x.raw()) - r.half.x.raw(), int64_t(r.centre.x.raw()) + r.half.x.raw());
    int64_t py = std::clamp(cy, int64_t(r.centre.y.raw()) - r.half.y.raw(), int64_t(r.centre.y.raw()) + r.half.y.raw());
    return squared(cx - px) + squared(cy - py) < squared(int64_t(c.radius.raw()));
}

bool CollisionObject2D::overlaps(const CollisionObject2D &other) const
{
    return test(computeWorldShape(), shape, other.computeWorldShape(), other.shape);
}

CollisionObject2D::~CollisionObject2D()
{
    if (registeredIn_)
        registeredIn_->remove(*this, false);
}

void CollisionObject2D::engineEnterTree()
{
    Node2D::engineEnterTree();
    tree()->physics().add(*this);
}

void CollisionObject2D::engineExitTree()
{
    if (registeredIn_)
        registeredIn_->remove(*this);
    Node2D::engineExitTree();
}
