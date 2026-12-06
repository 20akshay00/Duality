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
    CHECK(!buildCollisionMesh("test/Sliver", {{0, 0, 0}, {1, 0, 0}, {2, 0, 0}}, m, error));
    CHECK(error.find("no triangles") != std::string::npos);
    // The generated C++ names its arrays and registers the mesh.
    CHECK(buildCollisionMesh("test/Level", level(), m, error));
    const std::string cpp = collisionMeshToCpp(m, "0");
    CHECK(cpp.find("const CollisionMesh dlCollisionMesh0{\"test/Level\"") != std::string::npos);
    CHECK(cpp.find("CollisionMeshEntry dlCollisionEntry0(dlCollisionMesh0);") != std::string::npos);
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
