#include "duality/core/math/scalar/intrinsics.h"
DL_ARM_FILE // 64-bit products throughout

#include "duality/core/math/geometry/convex_polygon.h"

namespace {

constexpr int FINE = 6; // the corner arithmetic's unit: 1/64 px (fx12 raw >> 6)

// Twice the signed area, in raw fx12 squared (64 bits: points within +-2^19 px... in
// practice a few hundred px, so the products stay far below 2^62).
int64_t doubleArea(const Vector2 *p, int n)
{
    int64_t a = 0;
    for (int i = 0; i < n; i++)
    {
        const Vector2 &u = p[i], &v = p[(i + 1) % n];
        a += int64_t(u.x.raw()) * v.y.raw() - int64_t(v.x.raw()) * u.y.raw();
    }
    return a;
}

int64_t crossRaw(Vector2 a, Vector2 b) { return int64_t(a.x.raw()) * b.y.raw() - int64_t(a.y.raw()) * b.x.raw(); }

} // namespace

int grownFaces(const Vector2 *p, int n, GrownFace *out)
{
    if (n == 2)
    {
        const Vector2 along = (p[1] - p[0]).normalized();
        const Vector2 side{along.y, -along.x};
        out[0] = {side, p[0], p[1]};
        out[1] = {-side, p[1], p[0]};
        out[2] = {along, p[1], p[1]};
        out[3] = {-along, p[0], p[0]};
        return 4;
    }
    for (int i = 0; i < n; i++)
    {
        const Vector2 a = p[i], b = p[(i + 1) % n], e = b - a;
        out[i] = {Vector2{e.y, -e.x}.normalized(), a, b};
    }
    return n;
}

int64_t edgeDistanceRaw(const GrownFace &f, Vector2 p)
{
    return (int64_t(f.normal.x.raw()) * (int64_t(p.x.raw()) - f.a.x.raw()) +
            int64_t(f.normal.y.raw()) * (int64_t(p.y.raw()) - f.a.y.raw())) >> 12;
}

int positionAlongEdge(const GrownFace &f, Vector2 p)
{
    const int64_t ex = int64_t(f.b.x.raw()) - f.a.x.raw(), ey = int64_t(f.b.y.raw()) - f.a.y.raw();
    // A capsule's end cap has no edge to be beside: the point's own circle decides. Reporting
    // "beside" here took a point diagonally past the end, 14 px out with a 12 px radius, as inside.
    if (ex == 0 && ey == 0)
        return -1;
    const int64_t s = ex * (int64_t(p.x.raw()) - f.a.x.raw()) + ey * (int64_t(p.y.raw()) - f.a.y.raw());
    if (s < 0)
        return -1;
    return s > ex * ex + ey * ey ? 1 : 0;
}

bool orientPolygon(Vector2 *points, int count)
{
    for (int i = 0; i < count; i++)
        for (int j = 0; j < i; j++)
            if (points[i] == points[j])
                return false;
    if (count < 3)
        return true;
    if (doubleArea(points, count) < 0)
        for (int i = 0, j = count - 1; i < j; i++, j--)
        {
            const Vector2 t = points[i];
            points[i] = points[j];
            points[j] = t;
        }
    // Convex: every corner turns the same way (straight corners allowed).
    for (int i = 0; i < count; i++)
    {
        const Vector2 a = points[i], b = points[(i + 1) % count], c = points[(i + 2) % count];
        if (crossRaw(b - a, c - b) < 0)
            return false;
    }
    return doubleArea(points, count) > 0;
}

int minkowskiSum(const Vector2 *a, int countA, const Vector2 *b, int countB, Vector2 *out)
{
    // A point: the other shape moved there.
    if (countA == 1 || countB == 1)
    {
        const Vector2 *poly = countA == 1 ? b : a, shift = countA == 1 ? a[0] : b[0];
        const int n = countA == 1 ? countB : countA;
        for (int i = 0; i < n; i++)
            out[i] = poly[i] + shift;
        return n;
    }
    // Both start at their lowest point (least y, then least x); their edges are then
    // merged in order of direction (the standard algorithm for convex polygons).
    auto lowest = [](const Vector2 *p, int n) {
        int k = 0;
        for (int i = 1; i < n; i++)
            if (p[i].y < p[k].y || (p[i].y == p[k].y && p[i].x < p[k].x))
                k = i;
        return k;
    };
    const int ia = lowest(a, countA), ib = lowest(b, countB);
    int i = 0, j = 0, n = 0;
    while (i < countA || j < countB)
    {
        const Vector2 pa = a[(ia + i) % countA], pb = b[(ib + j) % countB];
        if (n == 0 || !(out[n - 1] == pa + pb))
            out[n++] = pa + pb;
        const Vector2 ea = a[(ia + i + 1) % countA] - pa, eb = b[(ib + j + 1) % countB] - pb;
        const int64_t turn = crossRaw(ea, eb);
        if (j == countB || (i < countA && turn > 0))
            i++;
        else if (i == countA || turn < 0)
            j++;
        else
            i++, j++; // parallel edges: one longer edge
    }
    if (n > 1 && out[n - 1] == out[0])
        n--;
    return n;
}

bool polygonContains(Vector2 p, const Vector2 *points, int count, fx12 radius)
{
    const int64_t r = radius.raw();
    if (count == 1)
    {
        const int64_t vx = (int64_t(p.x.raw()) - points[0].x.raw()) >> FINE,
                      vy = (int64_t(p.y.raw()) - points[0].y.raw()) >> FINE;
        return vx * vx + vy * vy < (r >> FINE) * (r >> FINE);
    }
    GrownFace faces[MAX_GROWN_FACES];
    const int nf = grownFaces(points, count, faces);
    int deepest = 0;
    int64_t deepestGap = INT64_MIN;
    for (int f = 0; f < nf; f++)
    {
        const int64_t gap = edgeDistanceRaw(faces[f], p) - r;
        if (gap >= 0)
            return false;
        if (gap > deepestGap)
            deepestGap = gap, deepest = f;
    }
    const GrownFace &f = faces[deepest];
    const int side = positionAlongEdge(f, p);
    if (side == 0 || r == 0)
        return true;
    const Vector2 corner = side < 0 ? f.a : f.b;
    const int64_t vx = (int64_t(p.x.raw()) - corner.x.raw()) >> FINE, vy = (int64_t(p.y.raw()) - corner.y.raw()) >> FINE;
    return vx * vx + vy * vy < (r >> FINE) * (r >> FINE);
}
