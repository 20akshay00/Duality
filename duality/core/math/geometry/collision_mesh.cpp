#include "duality/core/math/scalar/intrinsics.h"
DL_ARM_FILE // the per-triangle loop: transforms, normals, rejections

#include "duality/core/math/geometry/collision_mesh.h"

#include "duality/core/assert.h"
#include "duality/core/hash.h"

#include <algorithm>
#include <cstring>

// --- The list of meshes -------------------------------------------------------------------

namespace {

constinit CollisionMeshEntry *meshList = nullptr;

} // namespace

CollisionMeshEntry::CollisionMeshEntry(const CollisionMesh &mesh) : mesh_(&mesh), next_(meshList) { meshList = this; }

CollisionMeshEntry::~CollisionMeshEntry()
{
    for (CollisionMeshEntry **link = &meshList; *link; link = &(*link)->next_)
        if (*link == this)
        {
            *link = next_;
            break;
        }
}

const CollisionMesh *CollisionMesh::find(uint32_t id)
{
    for (const CollisionMeshEntry *e = meshList; e; e = e->next())
        if (e->mesh().id == id)
            return &e->mesh();
    return nullptr;
}

const CollisionMesh *CollisionMesh::find(const char *name)
{
    for (const CollisionMeshEntry *e = meshList; e; e = e->next())
        if (std::strcmp(e->mesh().name, name) == 0)
            return &e->mesh();
    return nullptr;
}

int CollisionMesh::count()
{
    int n = 0;
    for (const CollisionMeshEntry *e = meshList; e; e = e->next())
        n++;
    return n;
}

const CollisionMesh &CollisionMesh::at(int index)
{
    DL_ASSERT(index >= 0 && index < count(), "CollisionMesh::at(%d): there are %d meshes", index, count());
    const CollisionMeshEntry *e = meshList;
    for (int i = 0; i < index; i++)
        e = e->next();
    return e->mesh();
}

// --- Queries ------------------------------------------------------------------------------

namespace {

Vector3 absolute(Vector3 v) { return {abs(v.x), abs(v.y), abs(v.z)}; }

constexpr int64_t PLANE_MARGIN = 4; // fx12 raw: castMesh's plane rejection keeps triangles this much farther

// Calls visit(t) for each triangle listed in cell i whose own box reaches the box lo..hi (the mesh's
// metres); true if visit stopped it by returning true.
template <class Visit>
bool visitCell(const CollisionMesh &m, int i, Vector3 lo, Vector3 hi, Visit &visit)
{
    for (uint32_t k = m.cellStarts[i]; k < m.cellStarts[i + 1]; k++)
    {
        // A cell lists every triangle reaching into it, and a long wall or a big floor tile reaches into
        // many: skip those whose own box misses the query's before the exact test, which costs tenths of a
        // millisecond a triangle on the DS.
        const int t = m.cellTriangles[k];
        const Vector3 &a = m.vertices[m.triangles[t][0]], &b = m.vertices[m.triangles[t][1]],
                      &v = m.vertices[m.triangles[t][2]];
        if (std::max({a.x, b.x, v.x}) < lo.x || std::min({a.x, b.x, v.x}) > hi.x ||
            std::max({a.y, b.y, v.y}) < lo.y || std::min({a.y, b.y, v.y}) > hi.y ||
            std::max({a.z, b.z, v.z}) < lo.z || std::min({a.z, b.z, v.z}) > hi.z)
            continue;
        if (visit(t))
            return true;
    }
    return false;
}

// Calls visit(triangle index) for every triangle listed in the cells under the world box from `lo` to
// `hi` (taken into the mesh's space by `in`, the inverse of its placing); stops early when visit returns true. True if it stopped.
template <class Visit>
bool forTrianglesNear(const CollisionMesh &m, const Transform3D &in, Vector3 lo, Vector3 hi, Visit visit)
{
    // The world box in the mesh's space: its centre taken in, its half size through |inverse basis|.
    const Vector3 c = in * ((lo + hi) / 2), e = (hi - lo) / 2;
    const Vector3 h = absolute(in.basis.x) * e.x + absolute(in.basis.y) * e.y + absolute(in.basis.z) * e.z;
    const Vector3 boxLo = c - h, boxHi = c + h;
    const Vector3 end = m.bounds.end();
    if (boxHi.y < m.bounds.position.y || boxLo.y > end.y)
        return false;
    auto cell = [&](fx12 v, fx12 origin) { return int((v - origin).raw() >> m.cellShift); };
    const int c0 = std::max(cell(boxLo.x, m.gridX), 0), c1 = std::min(cell(boxHi.x, m.gridX), m.columns - 1);
    const int r0 = std::max(cell(boxLo.z, m.gridZ), 0), r1 = std::min(cell(boxHi.z, m.gridZ), m.rows - 1);
    for (int r = r0; r <= r1; r++)
        for (int col = c0; col <= c1; col++)
            if (visitCell(m, r * m.columns + col, boxLo, boxHi, visit))
                return true;
    return false;
}

// forTrianglesNear for a segment from a to b, both in the mesh's metres: only the cells its path crosses,
// each with the box of the piece of it over that row, not the whole segment's box. A long ray (a camera's
// spring arm, 4 m across 1 m cells) visits about half the cells, and fewer triangles pass the boxes.
template <class Visit>
bool forTrianglesAlong(const CollisionMesh &m, Vector3 a, Vector3 b, Visit visit)
{
    constexpr fx12 PAD = fx12::fromRaw(16); // 4 mm: covers the clipped ends' rounding
    if (std::max(a.y, b.y) < m.bounds.position.y || std::min(a.y, b.y) > m.bounds.end().y)
        return false;
    const Vector3 d = b - a;
    auto cell = [&](fx12 v, fx12 origin) { return int((v - origin).raw() >> m.cellShift); };
    const int r0 = std::max(cell(std::min(a.z, b.z) - PAD, m.gridZ), 0);
    const int r1 = std::min(cell(std::max(a.z, b.z) + PAD, m.gridZ), m.rows - 1);
    for (int r = r0; r <= r1; r++)
    {
        // The segment's piece with z in this row: its fractions along d, from where it crosses the row's edges.
        const fx12 z0 = m.gridZ + fx12::fromRaw(r << m.cellShift) - PAD;
        const fx12 z1 = z0 + fx12::fromRaw(1 << m.cellShift) + PAD + PAD;
        int64_t u0 = 0, u1 = 4096; // fractions, raw fx12
        if (d.z != 0)
        {
            const int64_t ua = hw::div64by64(int64_t((z0 - a.z).raw()) * 4096, d.z.raw());
            const int64_t ub = hw::div64by64(int64_t((z1 - a.z).raw()) * 4096, d.z.raw());
            u0 = std::max<int64_t>(std::min(ua, ub), 0);
            u1 = std::min<int64_t>(std::max(ua, ub), 4096);
            if (u0 > u1)
                continue;
        }
        const Vector3 p = a + d * fx12::fromRaw(int32_t(u0)), q = a + d * fx12::fromRaw(int32_t(u1));
        const Vector3 pad{PAD, PAD, PAD};
        const Vector3 lo = Vector3{std::min(p.x, q.x), std::min(p.y, q.y), std::max(std::min(p.z, q.z), z0)} - pad;
        const Vector3 hi = Vector3{std::max(p.x, q.x), std::max(p.y, q.y), std::min(std::max(p.z, q.z), z1)} + pad;
        const int c0 = std::max(cell(lo.x, m.gridX), 0), c1 = std::min(cell(hi.x, m.gridX), m.columns - 1);
        for (int col = c0; col <= c1; col++)
            if (visitCell(m, r * m.columns + col, lo, hi, visit))
                return true;
    }
    return false;
}

// A triangle of the placed mesh as a core: its world corners and its two faces' normals.
struct WorldTriangle
{
    Vector3 corners[3], normals[2];

    WorldTriangle(const CollisionMesh &m, const Transform3D &place, int t)
    {
        for (int k = 0; k < 3; k++)
            corners[k] = place * m.vertices[m.triangles[t][k]];
        coreNormals(corners, TRIANGLE_TOPOLOGY, corners[0], normals);
    }
    ConvexCore core() const { return {corners, normals, 3, &TRIANGLE_TOPOLOGY}; }
};

} // namespace

namespace {

// Which side of the edge e0 -> e1 a ray from `start` along `step` passes: step . ((e1 - e0) x (start - e0)),
// in raw units, exact (edges under 16 m and points under 64 m apart keep it under 2^55).
int64_t edgeSide(Vector3 e0, Vector3 e1, Vector3 start, Vector3 step)
{
    const int64_t ex = (e1.x - e0.x).raw(), ey = (e1.y - e0.y).raw(), ez = (e1.z - e0.z).raw();
    const int64_t sx = (start.x - e0.x).raw(), sy = (start.y - e0.y).raw(), sz = (start.z - e0.z).raw();
    return (ey * sz - ez * sy) * step.x.raw() + (ez * sx - ex * sz) * step.y.raw() +
           (ex * sy - ey * sx) * step.z.raw();
}

// castMesh for a point (a ray): the earliest triangle its path crosses. Worked in the mesh's own metres
// (a fraction along a line is the same after any affine map), from the planes the converter stored, so no
// triangle is placed in the world but the one hit, for its normal. Per triangle: the ends' heights over
// its plane (two dot products), then for those it crosses three exact edge tests; one divide for the hit.
// The general test costs tenths of a millisecond a triangle on the DS. A triangle has no inside: a ray
// starting on one passes.
bool castRayMesh(const CollisionMesh &mesh, const Transform3D &place, const Transform3D &in, Vector3 from,
                 Vector3 motion, CastHit3D &hit)
{
    DL_ASSERT(mesh.planes, "collision mesh '%s' has no triangle planes: convert it again", mesh.name);
    const Vector3 start = in * from, step = in.basis * motion; // in the mesh's metres
    int best = -1;
    int64_t bestAbove = 0, bestDrop = 1; // the best crossing's fraction: bestAbove / bestDrop
    forTrianglesAlong(mesh, start, start + step, [&](int t) {
        const Vector3 n = mesh.planes[t].normal;
        if (n == Vector3{})
            return false; // flattened by the converter's rounding
        const Vector3 &a = mesh.vertices[mesh.triangles[t][0]], &b = mesh.vertices[mesh.triangles[t][1]],
                      &c = mesh.vertices[mesh.triangles[t][2]];
        const int64_t above = n.rawDot(start - a), after = above + n.rawDot(step); // heights, scale 2^24
        if (above == 0 || (above > 0 ? after > 0 : after < 0))
            return false; // starts on its plane, or doesn't reach it
        const int64_t drop = above - after; // same sign as above: the fraction above / drop is in 0..1
        // Earlier than the best so far? above / drop < bestAbove / bestDrop, both denominators made positive.
        const int64_t sign = drop > 0 ? 1 : -1, bs = bestDrop > 0 ? 1 : -1;
        if (best >= 0 && (above * sign) * (bestDrop * bs) >= (bestAbove * bs) * (drop * sign))
            return false;
        // Through the triangle when the ray passes each edge on the same side: the sign of the ray's step
        // against the edge and the start, worked exactly in integers, so two triangles sharing an edge get
        // exactly opposite signs there and no ray slips between them.
        const int64_t ab = edgeSide(a, b, start, step), bc = edgeSide(b, c, start, step),
                      ca = edgeSide(c, a, start, step);
        if ((ab > 0 || bc > 0 || ca > 0) && (ab < 0 || bc < 0 || ca < 0))
            return false;
        best = t;
        bestAbove = above;
        bestDrop = drop;
        return false;
    });
    if (best < 0)
        return false;
    const WorldTriangle tri(mesh, place, best);
    hit.t = fx12::fromRaw(int32_t(hw::div64by64(bestAbove << 12, bestDrop)));
    // Finer than motion * t on a long ray: each part of the motion scaled by the fraction exactly.
    auto part = [&](fx12 m) { return fx12::fromRaw(int32_t(hw::div64by64(int64_t(m.raw()) * bestAbove, bestDrop))); };
    hit.travel = {part(motion.x), part(motion.y), part(motion.z)};
    hit.normal = tri.normals[0].dot(motion) <= 0 ? tri.normals[0] : tri.normals[1]; // the face it met
    hit.depth = 0;
    return true;
}

} // namespace

bool castMesh(const CollisionMesh &mesh, const Transform3D &place, const Transform3D &placeInverse, Vector3 centre,
              Vector3 halfAxis, bool segment, Vector3 motion, fx12 radius, CastHit3D &hit, StartInside start)
{
    if (radius == 0 && !segment)
        return castRayMesh(mesh, place, placeInverse, centre, motion, hit);
    const Vector3 reach = absolute(halfAxis) + Vector3{radius, radius, radius};
    const Vector3 to = centre + motion;
    const Vector3 lo = Vector3{std::min(centre.x, to.x), std::min(centre.y, to.y), std::min(centre.z, to.z)} - reach;
    const Vector3 hi = Vector3{std::max(centre.x, to.x), std::max(centre.y, to.y), std::max(centre.z, to.z)} + reach;
    bool found = false;
    // A triangle reaching into several cells is listed in each, and a long cast (a camera's spring arm)
    // spans many: in the look test over half the exact tests were repeats. Each triangle is tested once;
    // past the list's room a repeat is only tested again, never missed.
    const int64_t coreReach = int64_t(radius.raw()) + halfAxis.length().raw() + 4 * PLANE_MARGIN;
    uint16_t tested[48];
    int testedCount = 0;
    forTrianglesNear(mesh, placeInverse, lo, hi, [&](int t) {
        for (int i = 0; i < testedCount; i++)
            if (tested[i] == t)
                return false;
        if (testedCount < 48)
            tested[testedCount++] = uint16_t(t);
        const WorldTriangle tri(mesh, place, t);
        // Over the whole motion the moving core's heights over the triangle's plane span at most the
        // centre's, plus the half axis's, plus the motion's. All farther than the radius on one side: it
        // can't touch. Three dot products against the exact test's hundreds of wide products; the margin
        // (about 1 mm) covers the heights' rounding.
        const Vector3 n = tri.normals[0];
        const int64_t height = n.rawDot(centre - tri.corners[0]) >> 12, axis = n.rawDot(halfAxis) >> 12,
                      rise = n.rawDot(motion) >> 12;
        const int64_t span = (axis < 0 ? -axis : axis) + PLANE_MARGIN;
        const int64_t low = height - span + std::min<int64_t>(rise, 0), high = height + span + std::max<int64_t>(rise, 0);
        if (low > radius.raw() || high < -int64_t(radius.raw()))
            return false;
        // A long cast's box holds many triangles nowhere near its path. The triangle's bounding sphere
        // farther from the centre's path than the core's reach: it can't touch. Two dot products, a divide
        // and a square root, against the exact test's tenths of a millisecond; the margin covers rounding.
        const Vector3 middle = (tri.corners[0] + tri.corners[1] + tri.corners[2]) / 3;
        int64_t spreadSq = 0;
        for (const Vector3 &c : tri.corners)
            spreadSq = std::max(spreadSq, (c - middle).rawDot(c - middle));
        const Vector3 offset = middle - centre;
        const int64_t along = offset.rawDot(motion), travelSq = motion.rawDot(motion);
        const fx12 nearest = along <= 0 || travelSq == 0 ? fx12(0)
                             : along >= travelSq         ? fx12(1)
                                                         : fx12::fromRaw(int32_t(hw::div64by64(along << 12, travelSq)));
        const Vector3 apart = offset - motion * nearest;
        const int64_t touchAt = coreReach + hw::sqrt64(uint64_t(spreadSq));
        if (apart.rawDot(apart) > touchAt * touchAt)
            return false;
        CastHit3D h;
        const bool touched = segment ? castSegmentCore(centre, halfAxis, motion, tri.core(), radius, h, start)
                                     : castPointCore(centre, motion, tri.core(), radius, h, start);
        if (touched && (!found || h.t < hit.t))
        {
            hit = h;
            found = true;
        }
        return false;
    });
    return found;
}

bool meshNear(const CollisionMesh &mesh, const Transform3D &place, const Transform3D &placeInverse, fx12 placeScale,
              Vector3 a, Vector3 b, fx12 radius)
{
    const Vector3 r{radius, radius, radius};
    const Vector3 lo = Vector3{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)} - r;
    const Vector3 hi = Vector3{std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)} + r;
    // The ends in the mesh's metres and the radius there: a triangle whose plane both ends are farther
    // from, on one side, can't be near. Two dot products against building the triangle in the world and
    // the exact distance. The radius is divided by the smallest scale an "even" one allows (1/64 under
    // placeScale) and rounded up, plus a margin for the ends' and the stored planes' rounding.
    const int32_t smallestScale = placeScale.raw() - placeScale.raw() / 64 - 1;
    const bool byPlanes = smallestScale > 0 && mesh.planes;
    const Vector3 la = placeInverse * a, lb = placeInverse * b;
    const int64_t reach =
        byPlanes ? hw::div64by64(int64_t(radius.raw()) * 4096 + smallestScale - 1, smallestScale) + 2 * PLANE_MARGIN : 0;
    return forTrianglesNear(mesh, placeInverse, lo, hi, [&](int t) {
        if (byPlanes && mesh.planes[t].normal != Vector3{})
        {
            const TrianglePlane &p = mesh.planes[t];
            const int64_t ha = (p.normal.rawDot(la) >> 12) - p.offset.raw(), hb = (p.normal.rawDot(lb) >> 12) - p.offset.raw();
            if ((ha > reach && hb > reach) || (ha < -reach && hb < -reach))
                return false;
        }
        const WorldTriangle tri(mesh, place, t);
        Vector3 nearest, normal;
        const fx12 d = a == b ? coreDistance(tri.core(), a, nearest, normal)
                              : coreSegmentDistance(tri.core(), a, b, normal);
        return d < radius;
    });
}

int trianglesNear(const CollisionMesh &mesh, const Transform3D &placeInverse, Vector3 lo, Vector3 hi, uint16_t *out,
                  int capacity)
{
    DL_ASSERT(mesh.planes, "collision mesh '%s' has no triangle planes: convert it again", mesh.name);
    int count = 0;
    forTrianglesNear(mesh, placeInverse, lo, hi, [&](int t) {
        if (mesh.planes[t].normal == Vector3{})
            return false; // flattened by the converter's rounding: nothing to push against
        // A triangle crossing several cells is listed in each: keep the first.
        for (int i = 0; i < count; i++)
            if (out[i] == t)
                return false;
        DL_ASSERT(count < capacity, "collision mesh '%s': more than %d triangles near one body", mesh.name, capacity);
        out[count++] = uint16_t(t);
        return false;
    });
    return count;
}

bool pushOutOfMeshTriangle(const CollisionMesh &mesh, int t, Vector3 a, Vector3 b, fx12 radius, PushOut &out)
{
    const Vector3 c[3] = {mesh.vertices[mesh.triangles[t][0]], mesh.vertices[mesh.triangles[t][1]],
                          mesh.vertices[mesh.triangles[t][2]]};
    return pushOutOfTriangle(a, b, radius, c, mesh.planes[t].normal, mesh.planes[t].offset, out);
}
