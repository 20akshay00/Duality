// Tests for mesh collision (3D-19): the converter's grid builder, casts against a mesh, a character
// walking up a ramp, rays and areas against a mesh, a moved mesh body.

#include "duality/asset_pipeline/models/collision_mesh_builder.h"
#include "duality/nodes/3d/physics/area3d.h"
#include "duality/nodes/3d/physics/character_body3d.h"
#include "duality/nodes/3d/physics/static_body3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <cmath>
#include <string>

namespace {

using Corners = std::vector<std::array<double, 3>>;

bool near(fx12 a, fx12 b, int tolerance) { return (a - b).raw() <= tolerance && (b - a).raw() <= tolerance; }
constexpr int MM = 4096 / 500; // within 2 mm
constexpr int N = 4096 / 100;  // normals: within 0.01
bool near(Vector3 a, Vector3 b, int tolerance)
{
    return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance) && near(a.z, b.z, tolerance);
}

void quad(Corners &c, std::array<double, 3> a, std::array<double, 3> b, std::array<double, 3> d,
          std::array<double, 3> e)
{
    c.insert(c.end(), {a, b, d, a, d, e});
}

// A level: a floor 40 m square at y = 0, a ramp from x = 5 up to y = 2 at x = 10, a plateau to x = 15.
Corners level()
{
    Corners c;
    quad(c, {-20, 0, -20}, {-20, 0, 20}, {5, 0, 20}, {5, 0, -20});
    quad(c, {5, 0, -5}, {5, 0, 5}, {10, 2, 5}, {10, 2, -5});
    quad(c, {10, 2, -5}, {10, 2, 5}, {15, 2, 5}, {15, 2, -5});
    return c;
}

struct MeshLevel
{
    ConvertedCollisionMesh data;
    CollisionMesh mesh;
    CollisionMeshEntry entry;
    explicit MeshLevel(const Corners &corners) : mesh(build(corners, data)), entry(mesh) {}
    static CollisionMesh build(const Corners &corners, ConvertedCollisionMesh &data)
    {
        std::string error;
        CHECK(buildCollisionMesh("test/Level", corners, data, error));
        return collisionMeshView(data);
    }
};

} // namespace

TEST(collision_mesh_builder_splits_and_grids)
{
    ConvertedCollisionMesh m;
    std::string error;
    CHECK(buildCollisionMesh("test/Level", level(), m, error));
    // Every edge at most 16 m (the 40 m floor was split).
    for (size_t t = 0; t < m.triangles.size(); t += 3)
        for (int k = 0; k < 3; k++)
        {
            const Vector3 a = m.vertices[m.triangles[t + k]], b = m.vertices[m.triangles[t + (k + 1) % 3]];
            CHECK((a - b).length() <= fx12(CollisionMesh::MAX_TRIANGLE_EDGE));
        }
    CHECK(m.triangleCount() > 6);
    CHECK(m.cellShift >= CollisionMesh::MIN_CELL_SHIFT && m.cellShift <= CollisionMesh::MAX_CELL_SHIFT);
    CHECK(int(m.cellStarts.size()) == m.columns * m.rows + 1);
    CHECK(m.cellStarts.back() == m.cellTriangles.size());
    CHECK(m.bounds.position == (Vector3{-20, 0, -20}) && m.bounds.size == (Vector3{35, 2, 40}));
    // Every triangle is listed somewhere; a sliver is dropped; nothing at all is an error.
    std::vector<bool> listed(size_t(m.triangleCount()), false);
    for (uint16_t t : m.cellTriangles)
        listed[t] = true;
    CHECK(std::find(listed.begin(), listed.end(), false) == listed.end());
    // Each triangle's plane: unit normal, through all three stored corners.
    CHECK(int(m.planes.size()) == m.triangleCount());
    for (int t = 0; t < m.triangleCount(); t++)
    {
        const TrianglePlane &p = m.planes[size_t(t)];
        CHECK(near(p.normal.length(), 1, 2));
        for (int k = 0; k < 3; k++)
            CHECK(near(p.normal.dot(m.vertices[m.triangles[size_t(t) * 3 + k]]), p.offset, 2));
    }
    CHECK(!buildCollisionMesh("test/Sliver", {{0, 0, 0}, {1, 0, 0}, {2, 0, 0}}, m, error));
    CHECK(error.find("no triangles") != std::string::npos);
    // The generated C++ names its arrays and registers the mesh.
    CHECK(buildCollisionMesh("test/Level", level(), m, error));
    const std::string cpp = collisionMeshToCpp(m, "0");
    CHECK(cpp.find("const CollisionMesh dlCollisionMesh0{\"test/Level\"") != std::string::npos);
    CHECK(cpp.find("CollisionMeshEntry dlCollisionEntry0(dlCollisionMesh0);") != std::string::npos);
    CHECK(cpp.find("dlCollisionCellTriangles0,\n    dlCollisionPlanes0};") != std::string::npos);
}

TEST(collision_density_counts_what_one_body_is_handed)
{
    // Two floors of 40 triangles each in a metre square, 5 m apart: a body is handed one floor, not both.
    Corners c;
    for (double y : {0.0, 5.0})
        for (int i = 0; i < 20; i++)
            quad(c, {i * 0.05, y, 0}, {i * 0.05, y, 1}, {i * 0.05 + 0.05, y, 1}, {i * 0.05 + 0.05, y, 0});
    ConvertedCollisionMesh m;
    std::string error;
    CHECK(buildCollisionMesh("test/Stack", c, m, error));
    const BusiestBodyPlace stacked = mostTrianglesNearABody(m, {});
    CHECK(stacked.triangles == 40);
    CHECK(stacked.centre[0] >= -1 && stacked.centre[0] <= 2 && stacked.centre[2] >= -1 && stacked.centre[2] <= 2);

    // A body as tall as the gap reaches both.
    CollisionBodySize tall;
    tall.height = 5;
    CHECK(mostTrianglesNearABody(m, tall).triangles == 80);

    // The count never falls below what the engine hands a body there (trianglesNear, as moveAndSlide asks).
    // Default body: reach 2 x 0.3 + 0.1 across, and 1.8 / 2 - 0.3 more up and down.
    const CollisionMesh view = collisionMeshView(m);
    uint16_t found[128];
    for (int quarter = -4; quarter <= 8; quarter++)
    {
        const Vector3 centre{fx12::fromRaw(quarter * 1024), fx12(1.0), fx12(0.5)};
        const fx12 reach = fx12(0.7);
        const fx12 up = fx12(0.6) + reach;
        const int n = trianglesNear(view, Transform3D{}, centre - Vector3{reach, up, reach},
                                    centre + Vector3{reach, up, reach}, found, 128);
        CHECK(n <= stacked.triangles);
    }
}

TEST(character_3d_walks_up_a_mesh_ramp)
{
    MeshLevel level{::level()};
    CHECK(CollisionMesh::find("test/Level") == &level.mesh);
    Node3D root;
    CharacterBody3D player;
    StaticBody3D ground;
    player.position = {0, 1.5, 0};
    ground.shape = CollisionShape3D::Mesh;
    ground.collisionMesh = &level.mesh;
    root.addChild(player);
    root.addChild(ground);
    SceneTree tree;
    tree.setRoot(root);

    const fx12 gravity = 0.0027;
    player.velocity = {0, -1, 0};
    player.moveAndSlide();
    CHECK(player.isOnFloor() && near(player.position.y, 1, MM));
    bool climbed = false;
    for (int frame = 0; frame < 140; frame++) // 0.1 m a frame: onto the plateau, short of its far edge
    {
        player.velocity.x = 0.1;
        player.velocity.y = player.isOnFloor() ? -gravity : player.velocity.y - gravity;
        player.moveAndSlide();
        climbed = climbed || (player.isOnFloor() && player.floorNormal().x < 0); // on the ramp's slope
    }
    CHECK(climbed);
    // On the plateau: 2 m up, standing on it.
    CHECK(player.position.x > 11 && player.position.x < 16);
    CHECK(player.isOnFloor() && near(player.position.y, 3, MM));
    CHECK(near(player.floorNormal().y, 1, 41));
}

TEST(character_3d_on_a_mesh_scaled_evenly_or_not)
{
    // Push-out works in the mesh's own metres: scaled by 2 the level's floor is still at y = 0 and its
    // plateau at 4; scaled unevenly it can't be used.
    MeshLevel level{::level()};
    Node3D root;
    CharacterBody3D player;
    StaticBody3D ground;
    player.position = {24, 6, 0};
    ground.shape = CollisionShape3D::Mesh;
    ground.collisionMesh = &level.mesh;
    ground.scale = {2, 2, 2};
    root.addChild(player);
    root.addChild(ground);
    SceneTree tree;
    tree.setRoot(root);
    player.velocity = {0, -2, 0};
    player.moveAndSlide();
    CHECK(player.isOnFloor() && near(player.position.y, 5, MM) && near(player.floorNormal().y, 1, 41));

    Node3D root2;
    CharacterBody3D player2;
    StaticBody3D stretched;
    player2.position = {0, 3, 0};
    stretched.shape = CollisionShape3D::Mesh;
    stretched.collisionMesh = &level.mesh;
    stretched.scale = {1, 2, 1};
    root2.addChild(player2);
    root2.addChild(stretched);
    SceneTree tree2;
    tree2.setRoot(root2);
    player2.velocity = {0, -2.5, 0};
    CHECK_PANICS(player2.moveAndSlide());
}

TEST(mesh_casts_skip_only_triangles_they_cannot_touch)
{
    // castMesh and meshNear skip triangles by their boxes and planes before the exact test. Against a
    // turned, moved level, both must agree with the exact test run on every triangle.
    // Also with the level scaled up evenly: meshNear's plane test then works with the radius scaled down.
    MeshLevel level{::level()};
    const CollisionMesh &m = level.mesh;
    for (const fx12 scale : {fx12(1), fx12(2)})
    {
        const Transform3D place = Transform3D::fromPositionEulerScale({1, 0.5, -2}, {0, 5000, 0}, {scale, scale, scale});
        const Transform3D placeInverse = place.affineInverse();
        std::vector<Vector3> corners(size_t(m.triangleCount) * 3), normals(size_t(m.triangleCount) * 2);
        for (int t = 0; t < m.triangleCount; t++)
        {
            for (int k = 0; k < 3; k++)
                corners[size_t(t) * 3 + k] = place * m.vertices[m.triangles[t][k]];
            coreNormals(&corners[size_t(t) * 3], TRIANGLE_TOPOLOGY, corners[size_t(t) * 3], &normals[size_t(t) * 2]);
        }
        uint32_t seed = 1;
        auto random = [&](double lo, double hi) { // fx12 from a double is compile-time only: raw units
            seed = seed * 1664525u + 1013904223u;
            const int32_t rlo = int32_t(lo * 4096), rhi = int32_t(hi * 4096);
            return fx12::fromRaw(rlo + int32_t((seed >> 8) % uint32_t(rhi - rlo + 1)));
        };
        int casts = 0, hits = 0, mismatches = 0;
        for (int i = 0; i < 3000; i++)
        {
            const Vector3 centre{random(-20, 15), random(-0.5, 4), random(-20, 20)};
            const Vector3 halfAxis = i % 3 == 0 ? Vector3{} : Vector3{random(-0.3, 0.3), random(0, 0.6), random(-0.3, 0.3)};
            const Vector3 motion{random(-2, 2), random(-3, 1), random(-2, 2)};
            const fx12 radius = random(0.1, 0.6);
            const bool segment = halfAxis != Vector3{};
            CastHit3D fromMesh, h;
            const bool meshHit = castMesh(m, place, placeInverse, centre, halfAxis, segment, motion, radius, fromMesh);
            bool anyHit = false, anyNear = false;
            fx12 earliest = 2;
            for (int t = 0; t < m.triangleCount; t++)
            {
                const ConvexCore core{&corners[size_t(t) * 3], &normals[size_t(t) * 2], 3, &TRIANGLE_TOPOLOGY};
                const bool touched = segment ? castSegmentCore(centre, halfAxis, motion, core, radius, h)
                                             : castPointCore(centre, motion, core, radius, h);
                if (touched)
                    anyHit = true, earliest = std::min(earliest, h.t);
                Vector3 nearest, normal;
                const fx12 d = segment ? coreSegmentDistance(core, centre - halfAxis, centre + halfAxis, normal)
                                       : coreDistance(core, centre, nearest, normal);
                anyNear |= d < radius;
            }
            casts++;
            hits += anyHit;
            mismatches += meshHit != anyHit || (meshHit && fromMesh.t != earliest) ||
                          meshNear(m, place, placeInverse, scale, centre - halfAxis, centre + halfAxis, radius) != anyNear;
        }
        CHECK(mismatches == 0);
        CHECK(hits > casts / 10); // enough of them touch something to mean anything
    }
}

TEST(mesh_rays_agree_with_the_exact_test)
{
    // A ray (radius 0) takes castMesh's own path, worked in the mesh's metres from its stored planes.
    // Against a turned, moved level it must meet the face the general test run on every triangle meets,
    // with its normal, at a point within 2 mm of that triangle's plane. (Both round, the stored plane
    // here and the turned corners there, by about a millimetre; a ray meeting a slope at a shallow angle
    // turns that into a centimetre along itself, so `t` is not compared.) A ray grazing an edge may go
    // either way.
    MeshLevel level{::level()};
    const CollisionMesh &m = level.mesh;
    const Transform3D place = Transform3D::fromPositionEulerScale({1, 0.5, -2}, {0, 5000, 0}, {1, 1, 1});
    std::vector<Vector3> corners(size_t(m.triangleCount) * 3), normals(size_t(m.triangleCount) * 2);
    for (int t = 0; t < m.triangleCount; t++)
    {
        for (int k = 0; k < 3; k++)
            corners[size_t(t) * 3 + k] = place * m.vertices[m.triangles[t][k]];
        coreNormals(&corners[size_t(t) * 3], TRIANGLE_TOPOLOGY, corners[size_t(t) * 3], &normals[size_t(t) * 2]);
    }
    uint32_t seed = 7;
    auto random = [&](double lo, double hi) {
        seed = seed * 1664525u + 1013904223u;
        const int32_t rlo = int32_t(lo * 4096), rhi = int32_t(hi * 4096);
        return fx12::fromRaw(rlo + int32_t((seed >> 8) % uint32_t(rhi - rlo + 1)));
    };
    int rays = 0, hits = 0, wrongHit = 0, wrongWhere = 0;
    for (int i = 0; i < 3000; i++)
    {
        const Vector3 from{random(-20, 15), random(-0.5, 5), random(-20, 20)};
        const Vector3 motion{random(-6, 6), random(-6, 3), random(-6, 6)};
        CastHit3D fromMesh, h;
        const bool meshHit = castMesh(m, place, place.affineInverse(), from, {}, false, motion, 0, fromMesh, StartInside::Ignore);
        bool anyHit = false;
        fx12 earliest = 2;
        Vector3 normal, corner;
        for (int t = 0; t < m.triangleCount; t++)
        {
            const ConvexCore core{&corners[size_t(t) * 3], &normals[size_t(t) * 2], 3, &TRIANGLE_TOPOLOGY};
            if (castPointCore(from, motion, core, 0, h, StartInside::Ignore) && h.t < earliest)
                anyHit = true, earliest = h.t, normal = h.normal, corner = corners[size_t(t) * 3];
        }
        rays++;
        hits += anyHit;
        if (meshHit != anyHit)
        {
            wrongHit++; // a ray grazing an edge: counted, a few allowed below

            continue;
        }
        if (meshHit && (!near(fromMesh.normal, normal, N) ||
                        !near(normal.dot(from + fromMesh.travel - corner), 0, MM) ||
                        !near(fromMesh.travel, motion * fromMesh.t, MM)))
            wrongWhere++;
    }
    CHECK(wrongWhere == 0);
    CHECK(wrongHit <= rays / 500); // grazing an edge, at most a few in 3000
    CHECK(hits > rays / 10);
}

TEST(rays_and_areas_meet_a_moved_mesh)
{
    MeshLevel level{::level()};
    Node3D root;
    StaticBody3D ground;
    Area3D zone;
    ground.shape = CollisionShape3D::Mesh;
    ground.collisionMesh = &level.mesh;
    ground.position = {0, 1, 0}; // the whole level 1 m up
    zone.shape = CollisionShape3D::Sphere;
    zone.radius = 0.5;
    zone.position = {0, 1.4, 0}; // 0.4 above the floor: overlapping
    zone.mask = 1;
    root.addChild(ground);
    root.addChild(zone);
    SceneTree tree;
    tree.setRoot(root);

    RayQuery3D q;
    q.from = {7.5, 10, 0}; // over the ramp's middle: its surface at y = 1 + 1
    q.to = {7.5, -10, 0};
    const PhysicsHit3D hit = tree.physics3d().raycast(q);
    CHECK(hit && hit.collider == &ground && near(hit.point.y, 2, MM));
    CHECK(hit.normal.y > 0 && hit.normal.x < 0); // the ramp faces up and back towards -x
    q.from = {30, 10, 0}; // past the level's edge
    q.to = {30, -10, 0};
    CHECK(!tree.physics3d().raycast(q));

    CHECK(zone.overlaps(ground));
    zone.position = {0, 1.6, 0};
    CHECK(!zone.overlaps(ground));
}
