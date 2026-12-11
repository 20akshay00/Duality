#include "duality/asset_pipeline/models/collision_mesh_builder.h"

#include "duality/core/hash.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <sstream>

namespace {

using Point = std::array<double, 3>;
using Raw = std::array<int32_t, 3>;

constexpr int TRIANGLES_PER_CELL = 8; // the average the cell size aims at
constexpr int MAX_CELLS = 65536;

double distance(const Point &a, const Point &b)
{
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

Point midpoint(const Point &a, const Point &b) { return {(a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2}; }

// Halves a triangle across its longest edge until no edge is over the limit.
void split(const Point &a, const Point &b, const Point &c, std::vector<Point> &out)
{
    const double ab = distance(a, b), bc = distance(b, c), ca = distance(c, a);
    const double longest = std::max({ab, bc, ca});
    if (longest <= CollisionMesh::MAX_TRIANGLE_EDGE)
    {
        out.insert(out.end(), {a, b, c});
        return;
    }
    if (longest == ab)
        split(a, midpoint(a, b), c, out), split(midpoint(a, b), b, c, out);
    else if (longest == bc)
        split(a, b, midpoint(b, c), out), split(a, midpoint(b, c), c, out);
    else
        split(a, b, midpoint(c, a), out), split(midpoint(c, a), b, c, out);
}

int32_t rawOf(double v) { return int32_t(std::lround(v * 4096)); }

// The cells (first and last column and row) a triangle's x/z bounds cross.
struct CellBox
{
    int c0, c1, r0, r1;
};

CellBox cellsOf(const ConvertedCollisionMesh &m, const uint16_t *tri, int shift)
{
    int32_t x0 = INT32_MAX, x1 = INT32_MIN, z0 = INT32_MAX, z1 = INT32_MIN;
    for (int k = 0; k < 3; k++)
    {
        const Vector3 &v = m.vertices[tri[k]];
        x0 = std::min(x0, v.x.raw()), x1 = std::max(x1, v.x.raw());
        z0 = std::min(z0, v.z.raw()), z1 = std::max(z1, v.z.raw());
    }
    const int32_t gx = m.gridX.raw(), gz = m.gridZ.raw();
    return {(x0 - gx) >> shift, (x1 - gx) >> shift, (z0 - gz) >> shift, (z1 - gz) >> shift};
}

std::string hex32(uint32_t v)
{
    char text[16];
    std::snprintf(text, sizeof text, "0x%08lxu", static_cast<unsigned long>(v));
    return text;
}

std::string fxText(fx12 v) { return "fx12::fromRaw(" + std::to_string(v.raw()) + ")"; }
std::string vectorText(Vector3 v) { return "{" + fxText(v.x) + ", " + fxText(v.y) + ", " + fxText(v.z) + "}"; }

} // namespace

int ConvertedCollisionMesh::bytes() const
{
    return int(vertices.size() * sizeof(Vector3) + triangles.size() * 2 + cellStarts.size() * 4 +
               cellTriangles.size() * 2 + planes.size() * sizeof(TrianglePlane) + sizeof(CollisionMesh));
}

bool buildCollisionMesh(const std::string &name, const std::vector<std::array<double, 3>> &corners,
                        ConvertedCollisionMesh &out, std::string &error)
{
    out = {};
    out.name = name;
    std::vector<Point> pieces;
    for (size_t i = 0; i + 2 < corners.size(); i += 3)
        split(corners[i], corners[i + 1], corners[i + 2], pieces);

    // Vertices in fx12, shared; slivers dropped.
    std::map<Raw, int> index;
    std::vector<Raw> raws;
    auto vertex = [&](const Point &p) {
        const Raw r{rawOf(p[0]), rawOf(p[1]), rawOf(p[2])};
        auto [it, added] = index.try_emplace(r, int(raws.size()));
        if (added)
            raws.push_back(r);
        return it->second;
    };
    for (size_t i = 0; i < pieces.size(); i += 3)
    {
        const Point &a = pieces[i], &b = pieces[i + 1], &c = pieces[i + 2];
        const Point u{b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v{c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        const Point n{u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
        if (std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) / 2 < 1e-6)
            continue;
        const int ia = vertex(a), ib = vertex(b), ic = vertex(c);
        if (ia == ib || ib == ic || ic == ia)
            continue;
        out.triangles.insert(out.triangles.end(), {uint16_t(ia), uint16_t(ib), uint16_t(ic)});
    }
    if (out.triangles.empty())
        return error = "collision mesh '" + name + "' has no triangles", false;
    if (raws.size() > 65535 || out.triangles.size() / 3 > 65535)
        return error = "collision mesh '" + name + "' has " + std::to_string(raws.size()) + " vertices and " +
                       std::to_string(out.triangles.size() / 3) + " triangles (at most 65535 each): split it",
               false;
    for (const Raw &r : raws)
        out.vertices.push_back({fx12::fromRaw(r[0]), fx12::fromRaw(r[1]), fx12::fromRaw(r[2])});
    // Each triangle's plane from its stored corners, so the DS's tests see the same triangle.
    for (size_t t = 0; t < out.triangles.size(); t += 3)
    {
        auto real = [&](int k) {
            const Vector3 &v = out.vertices[out.triangles[t + k]];
            return Point{v.x.raw() / 4096.0, v.y.raw() / 4096.0, v.z.raw() / 4096.0};
        };
        const Point a = real(0), b = real(1), c = real(2);
        const Point u{b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v{c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        Point n{u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
        const double length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        for (double &x : n)
            x = length > 0 ? x / length : 0; // flattened by rounding to fx12: never pushes
        out.planes.push_back({{fx12::fromRaw(rawOf(n[0])), fx12::fromRaw(rawOf(n[1])), fx12::fromRaw(rawOf(n[2]))},
                              fx12::fromRaw(rawOf(n[0] * a[0] + n[1] * a[1] + n[2] * a[2]))});
    }
    Vector3 lo = out.vertices[0], hi = out.vertices[0];
    for (const Vector3 &v : out.vertices)
    {
        lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)};
        hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
    }
    out.bounds = {lo, hi - lo};
    out.gridX = lo.x;
    out.gridZ = lo.z;

    // The cell size: the smallest at which occupied cells average TRIANGLES_PER_CELL, within MAX_CELLS.
    const int triangleCount = out.triangleCount();
    for (int shift = CollisionMesh::MIN_CELL_SHIFT; shift <= CollisionMesh::MAX_CELL_SHIFT; shift++)
    {
        const int columns = ((hi.x - lo.x).raw() >> shift) + 1, rows = ((hi.z - lo.z).raw() >> shift) + 1;
        if (int64_t(columns) * rows > MAX_CELLS)
            continue;
        std::vector<int> counts(size_t(columns) * rows, 0);
        for (int t = 0; t < triangleCount; t++)
        {
            const CellBox b = cellsOf(out, &out.triangles[size_t(t) * 3], shift);
            for (int r = b.r0; r <= b.r1; r++)
                for (int c = b.c0; c <= b.c1; c++)
                    counts[size_t(r) * columns + c]++;
        }
        int64_t entries = 0, occupied = 0;
        for (int n : counts)
            entries += n, occupied += n > 0;
        out.cellShift = shift;
        out.columns = columns;
        out.rows = rows;
        if (entries >= int64_t(TRIANGLES_PER_CELL) * occupied || shift == CollisionMesh::MAX_CELL_SHIFT)
            break;
    }
    if (out.columns == 0 || int64_t(out.columns) * out.rows > MAX_CELLS)
        return error = "collision mesh '" + name + "' is too wide for its grid (8 m cells, at most 65536): split it",
               false;

    // Each cell's triangles, in triangle order.
    const size_t cells = size_t(out.columns) * out.rows;
    std::vector<std::vector<uint16_t>> lists(cells);
    for (int t = 0; t < triangleCount; t++)
    {
        const CellBox b = cellsOf(out, &out.triangles[size_t(t) * 3], out.cellShift);
        for (int r = b.r0; r <= b.r1; r++)
            for (int c = b.c0; c <= b.c1; c++)
                lists[size_t(r) * out.columns + c].push_back(uint16_t(t));
    }
    out.cellStarts.push_back(0);
    for (const std::vector<uint16_t> &list : lists)
    {
        out.cellTriangles.insert(out.cellTriangles.end(), list.begin(), list.end());
        out.cellStarts.push_back(uint32_t(out.cellTriangles.size()));
    }
    return true;
}

BusiestBodyPlace mostTrianglesNearABody(const ConvertedCollisionMesh &mesh, const CollisionBodySize &body)
{
    // CharacterBody3D::moveAndSlide's box: the capsule (half axis height / 2 - radius) grown by twice its
    // radius and the snap, stretched by the move. The move is taken along every axis at once (errs high).
    constexpr double STEP = 0.1;
    const double across = 2 * body.radius + body.floorSnapLength + body.move / 2 + STEP / 2;
    const double upDown = std::max(0.0, body.height / 2 - body.radius) + 2 * body.radius + body.floorSnapLength +
                          body.move / 2;

    // Each kept triangle's box grown by the body's half box: a centre inside it meets the triangle.
    struct GrownBox
    {
        double lo[3], hi[3];
    };
    std::vector<GrownBox> boxes;
    for (int t = 0; t < mesh.triangleCount(); t++)
    {
        if (mesh.planes[size_t(t)].normal == Vector3{})
            continue; // trianglesNear skips these too
        GrownBox b{{1e9, 1e9, 1e9}, {-1e9, -1e9, -1e9}};
        for (int k = 0; k < 3; k++)
        {
            const Vector3 &v = mesh.vertices[mesh.triangles[size_t(t) * 3 + k]];
            const double p[3] = {v.x.raw() / 4096.0, v.y.raw() / 4096.0, v.z.raw() / 4096.0};
            for (int a = 0; a < 3; a++)
                b.lo[a] = std::min(b.lo[a], p[a]), b.hi[a] = std::max(b.hi[a], p[a]);
        }
        const double grow[3] = {across, upDown, across};
        for (int a = 0; a < 3; a++)
            b.lo[a] -= grow[a], b.hi[a] += grow[a];
        boxes.push_back(b);
    }
    BusiestBodyPlace best;
    if (boxes.empty())
        return best;
    double lo[2] = {1e9, 1e9}, hi[2] = {-1e9, -1e9}; // x and z of every grown box
    for (const GrownBox &b : boxes)
        for (int a = 0; a < 2; a++)
            lo[a] = std::min(lo[a], b.lo[a * 2]), hi[a] = std::max(hi[a], b.hi[a * 2]);

    std::vector<const GrownBox *> column;
    std::vector<std::pair<double, int>> heights; // (y, +1 where a box starts, -1 past where it ends)
    for (double x = lo[0]; x <= hi[0] + STEP; x += STEP)
    {
        column.clear();
        for (const GrownBox &b : boxes)
            if (b.lo[0] <= x && x <= b.hi[0])
                column.push_back(&b);
        for (double z = lo[1]; z <= hi[1] + STEP && !column.empty(); z += STEP)
        {
            heights.clear();
            for (const GrownBox *b : column)
                if (b->lo[2] <= z && z <= b->hi[2])
                    heights.push_back({b->lo[1], 1}), heights.push_back({b->hi[1], -1});
            if (int(heights.size()) / 2 <= best.triangles)
                continue;
            // Starts before ends at one height: boxes that only touch still count, as in trianglesNear.
            std::sort(heights.begin(), heights.end(),
                      [](const auto &p, const auto &q) { return p.first < q.first || (p.first == q.first && p.second > q.second); });
            int count = 0;
            for (const auto &[y, change] : heights)
                if ((count += change) > best.triangles)
                    best = {count, {x, y, z}};
        }
    }
    return best;
}

CollisionMesh collisionMeshView(const ConvertedCollisionMesh &c)
{
    return {c.name.c_str(),
            core::hashName(c.name.c_str()),
            c.vertices.data(),
            int(c.vertices.size()),
            reinterpret_cast<const uint16_t(*)[3]>(c.triangles.data()),
            c.triangleCount(),
            c.bounds,
            c.gridX,
            c.gridZ,
            c.cellShift,
            c.columns,
            c.rows,
            c.cellStarts.data(),
            c.cellTriangles.data(),
            c.planes.data()};
}

std::string collisionMeshToCpp(const ConvertedCollisionMesh &c, const std::string &id)
{
    std::ostringstream o;
    o << "\n// collision mesh \"" << c.name << "\": " << c.triangleCount() << " triangles, " << c.vertices.size()
      << " vertices, " << c.columns << " x " << c.rows << " cells of " << (1 << c.cellShift) / 4096.0 << " m, "
      << c.bytes() << " bytes\n";
    o << "const Vector3 dlCollisionVertices" << id << "[] = {";
    for (size_t i = 0; i < c.vertices.size(); i++)
        o << (i % 2 == 0 ? "\n    " : " ") << vectorText(c.vertices[i]) << ",";
    o << "\n};\nconst uint16_t dlCollisionTriangles" << id << "[][3] = {";
    for (size_t t = 0; t < c.triangles.size(); t += 3)
        o << (t % 24 == 0 ? "\n    " : " ") << "{" << c.triangles[t] << ", " << c.triangles[t + 1] << ", "
          << c.triangles[t + 2] << "},";
    o << "\n};\nconst uint32_t dlCollisionCellStarts" << id << "[] = {";
    for (size_t i = 0; i < c.cellStarts.size(); i++)
        o << (i % 12 == 0 ? "\n    " : " ") << c.cellStarts[i] << ",";
    o << "\n};\nconst uint16_t dlCollisionCellTriangles" << id << "[] = {";
    for (size_t i = 0; i < c.cellTriangles.size(); i++)
        o << (i % 16 == 0 ? "\n    " : " ") << c.cellTriangles[i] << ",";
    o << "\n};\nconst TrianglePlane dlCollisionPlanes" << id << "[] = {";
    for (const TrianglePlane &p : c.planes)
        o << "\n    {" << vectorText(p.normal) << ", " << fxText(p.offset) << "},";
    o << "\n};\n";
    o << "const CollisionMesh dlCollisionMesh" << id << "{\"" << c.name << "\", " << hex32(core::hashName(c.name.c_str()))
      << ", dlCollisionVertices" << id << ", " << c.vertices.size() << ", dlCollisionTriangles" << id << ", "
      << c.triangleCount() << ",\n    AABB{" << vectorText(c.bounds.position) << ", " << vectorText(c.bounds.size)
      << "},\n    " << fxText(c.gridX) << ", " << fxText(c.gridZ) << ", " << c.cellShift << ", " << c.columns << ", "
      << c.rows << ", dlCollisionCellStarts" << id << ", dlCollisionCellTriangles" << id << ",\n    dlCollisionPlanes"
      << id << "};\n";
    o << "CollisionMeshEntry dlCollisionEntry" << id << "(dlCollisionMesh" << id << ");\n";
    return o.str();
}
