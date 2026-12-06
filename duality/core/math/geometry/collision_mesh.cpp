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

// Calls visit(triangle index) for every triangle listed in the cells under the world box from `lo` to
// `hi` (taken into the mesh's space); stops early when visit returns true. True if it stopped.
template <class Visit>
bool forTrianglesNear(const CollisionMesh &m, const Transform3D &place, Vector3 lo, Vector3 hi, Visit visit)
{
    // The world box in the mesh's space: its centre taken in, its half size through |inverse basis|.
    const Transform3D in = place.affineInverse();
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
                if (visit(m.cellTriangles[k]))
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

bool castMesh(const CollisionMesh &mesh, const Transform3D &place, Vector3 centre, Vector3 halfAxis, bool segment,
              Vector3 motion, fx12 radius, CastHit3D &hit, StartInside start)
{
    const Vector3 reach = absolute(halfAxis) + Vector3{radius, radius, radius};
    const Vector3 to = centre + motion;
    const Vector3 lo = Vector3{std::min(centre.x, to.x), std::min(centre.y, to.y), std::min(centre.z, to.z)} - reach;
    const Vector3 hi = Vector3{std::max(centre.x, to.x), std::max(centre.y, to.y), std::max(centre.z, to.z)} + reach;
    bool found = false;
    forTrianglesNear(mesh, place, lo, hi, [&](int t) {
        const WorldTriangle tri(mesh, place, t);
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
    return forTrianglesNear(mesh, place, lo, hi, [&](int t) {
        const WorldTriangle tri(mesh, place, t);
        Vector3 nearest, normal;
        const fx12 d = a == b ? coreDistance(tri.core(), a, nearest, normal)
                              : coreSegmentDistance(tri.core(), a, b, normal);
        return d < radius;
    });
}
