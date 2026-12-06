#include "duality/platform/pc/ds_display/polygon_clipper.h"

namespace polygon_clipper {
namespace {

// The six planes as (axis, sign): inside when sign * coordinate <= w.
struct Plane
{
    int axis; // 0 x, 1 y, 2 z
    int sign; // +1: coordinate <= w; -1: -coordinate <= w
};
constexpr Plane PLANES[6] = {{2, -1}, {2, +1}, {0, -1}, {0, +1}, {1, -1}, {1, +1}};

int32_t coordinate(const GxClipVertex &v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }

// w - sign * coordinate: >= 0 inside. 64 bits: both are 32-bit values.
int64_t distance(const GxClipVertex &v, Plane p) { return int64_t(v.w) - int64_t(p.sign) * coordinate(v, p.axis); }

int32_t lerp(int32_t a, int32_t b, int64_t num, int64_t den)
{
    return int32_t(a + int64_t((__int128(int64_t(b) - a) * num) / den));
}

// The point where the edge from `in` (inside) to `out` (outside) crosses the plane.
GxClipVertex crossing(const GxClipVertex &in, const GxClipVertex &out, Plane p)
{
    const int64_t dIn = distance(in, p), dOut = distance(out, p); // dIn >= 0 > dOut
    const int64_t den = dIn - dOut;
    GxClipVertex v;
    v.x = lerp(in.x, out.x, dIn, den);
    v.y = lerp(in.y, out.y, dIn, den);
    v.z = lerp(in.z, out.z, dIn, den);
    v.w = lerp(in.w, out.w, dIn, den);
    v.r = lerp(in.r, out.r, dIn, den);
    v.g = lerp(in.g, out.g, dIn, den);
    v.b = lerp(in.b, out.b, dIn, den);
    v.s = lerp(in.s, out.s, dIn, den);
    v.t = lerp(in.t, out.t, dIn, den);
    const int32_t onPlane = p.sign > 0 ? v.w : -v.w; // exactly on the plane
    (p.axis == 0 ? v.x : p.axis == 1 ? v.y : v.z) = onPlane;
    return v;
}

// Room while cutting: a convex polygon gains at most one vertex per plane (4 + 6), a concave
// quad (which GBATEK calls prohibited) may gain more; past the room, vertices are dropped.
constexpr int ROOM = 2 * MAX_VERTICES;

// One plane: `count` vertices of `in` into `out`; returns the new count.
int clipToPlane(const GxClipVertex *in, int count, GxClipVertex *out, Plane p)
{
    int n = 0;
    for (int i = 0; i < count && n < ROOM - 1; i++)
    {
        const GxClipVertex &a = in[i], &b = in[(i + 1) % count];
        const bool aIn = distance(a, p) >= 0, bIn = distance(b, p) >= 0;
        if (aIn)
            out[n++] = a;
        if (aIn != bIn)
            out[n++] = aIn ? crossing(a, b, p) : crossing(b, a, p);
    }
    return n;
}

} // namespace

bool crossesFarPlane(const GxClipVertex *vertices, int count)
{
    for (int i = 0; i < count; i++)
        if (distance(vertices[i], PLANES[1]) < 0)
            return true;
    return false;
}

bool inside(const GxClipVertex *vertices, int count)
{
    for (int i = 0; i < count; i++)
        for (Plane p : PLANES)
            if (distance(vertices[i], p) < 0)
                return false;
    return true;
}

int clip(const GxClipVertex *vertices, int count, GxClipVertex *out)
{
    GxClipVertex a[ROOM], b[ROOM];
    for (int i = 0; i < count; i++)
        a[i] = vertices[i];
    GxClipVertex *from = a, *to = b;
    for (Plane p : PLANES)
    {
        count = clipToPlane(from, count, to, p);
        if (count < 3) // a point or an edge on the plane: nothing left to draw
            return 0;
        GxClipVertex *swap = from;
        from = to;
        to = swap;
    }
    if (count > MAX_VERTICES) // only a concave quad gets here
        count = MAX_VERTICES;
    for (int i = 0; i < count; i++)
        out[i] = from[i];
    return count;
}

} // namespace polygon_clipper
