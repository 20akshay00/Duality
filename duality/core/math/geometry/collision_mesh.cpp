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
        {
            const int i = r * m.columns + col;
            for (uint32_t k = m.cellStarts[i]; k < m.cellStarts[i + 1]; k++)
            {
                // A cell lists every triangle reaching into it, and a long wall or a big floor tile reaches
                // into many: skip those whose own box misses the query's before the exact test, which costs
                // tenths of a millisecond a triangle on the DS.
                const int t = m.cellTriangles[k];
                const Vector3 &a = m.vertices[m.triangles[t][0]], &b = m.vertices[m.triangles[t][1]],
                              &v = m.vertices[m.triangles[t][2]];
                if (std::max({a.x, b.x, v.x}) < boxLo.x || std::min({a.x, b.x, v.x}) > boxHi.x ||
                    std::max({a.y, b.y, v.y}) < boxLo.y || std::min({a.y, b.y, v.y}) > boxHi.y ||
                    std::max({a.z, b.z, v.z}) < boxLo.z || std::min({a.z, b.z, v.z}) > boxHi.z)
                    continue;
                if (visit(t))
                    return true;
            }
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

bool castMesh(const CollisionMesh &mesh, const Transform3D &place, Vector3 centre, Vector3 halfAxis, bool segment,
              Vector3 motion, fx12 radius, CastHit3D &hit, StartInside start)
{
    const Vector3 reach = absolute(halfAxis) + Vector3{radius, radius, radius};
    const Vector3 to = centre + motion;
    const Vector3 lo = Vector3{std::min(centre.x, to.x), std::min(centre.y, to.y), std::min(centre.z, to.z)} - reach;
    const Vector3 hi = Vector3{std::max(centre.x, to.x), std::max(centre.y, to.y), std::max(centre.z, to.z)} + reach;
    bool found = false;
    forTrianglesNear(mesh, place.affineInverse(), lo, hi, [&](int t) {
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

bool meshNear(const CollisionMesh &mesh, const Transform3D &place, Vector3 a, Vector3 b, fx12 radius)
{
    const Vector3 r{radius, radius, radius};
    const Vector3 lo = Vector3{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)} - r;
    const Vector3 hi = Vector3{std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)} + r;
    return forTrianglesNear(mesh, place.affineInverse(), lo, hi, [&](int t) {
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
