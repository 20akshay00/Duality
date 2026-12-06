// Tests for the 3D view's collision shapes (editor/canvas/view_3d/collision_shape_lines.h): which nodes
// get lines, how many, where, and how bright.

#include "duality/nodes/3d/physics/area3d.h"
#include "duality/nodes/3d/physics/static_body3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "editor/canvas/view_3d/collision_shape_lines.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cmath>

namespace {

struct Shapes
{
    Node root;
    StaticBody3D body;
    Area3D area;
    SceneTree tree;
    OrbitCamera camera;

    Shapes()
    {
        body.shape = CollisionShape3D::Box;
        area.position = {3, 0, 0};
        root.addChild(body);
        root.addChild(area);
        tree.setRoot(root);
        tree.propagate();
        camera.setView(OrbitView::Front);
        camera.distance = 10;
    }
    std::vector<ViewLine> lines(const Node *selected = nullptr)
    {
        tree.propagate();
        return collisionShapeLines(root, selected, camera, 400, 300);
    }
};

} // namespace

TEST(collision_shape_lines_draw_each_shape)
{
    Shapes s;
    s.area.visible = false;
    CHECK(s.lines().size() == 12); // the box's edges; the hidden area draws nothing
    s.body.shape = CollisionShape3D::Sphere;
    const size_t circles = s.lines().size();
    CHECK(circles == 3 * 32);
    s.body.shape = CollisionShape3D::Capsule;
    CHECK(s.lines().size() == 2 * 32 + 4 + 4 * 16);
    s.body.shape = CollisionShape3D::WorldBoundary;
    CHECK(s.lines().size() == 10 + 3);
}

TEST(collision_shape_lines_follow_the_node_and_its_scale)
{
    // A sphere of radius 0.5 scaled by 2 one way spans 2 m across: its leftmost point at x - 1.
    Shapes s;
    s.area.visible = false;
    s.body.shape = CollisionShape3D::Sphere;
    s.body.position = {1, 0, 0};
    s.body.scale = {2, 1, 1};
    float leftmost = 1e9f, x, y;
    for (const ViewLine &l : s.lines())
        leftmost = std::min({leftmost, l.x0, l.x1});
    CHECK(s.camera.project({0, 0, 0}, 400, 300, x, y));
    CHECK(std::fabs(leftmost - x) < 1.5f);
}

TEST(collision_shape_lines_brighten_the_selection)
{
    Shapes s;
    const std::vector<ViewLine> none = s.lines(), chosen = s.lines(&s.area);
    CHECK(none.size() == 12 + 3 * 32 && chosen.size() == none.size());
    CHECK(none[0].alpha0 < 0.5f && chosen[0].alpha0 < 0.5f); // the body, first in the tree
    CHECK(none.back().alpha0 < 0.5f && chosen.back().alpha0 == 1.0f);
    CHECK(chosen[0].onSurfaces && chosen[0].behindAlpha > 0);
}

TEST(collision_shape_lines_draw_a_mesh_s_edges_once)
{
    // Two triangles sharing an edge: 5 edges.
    static const Vector3 VERTICES[] = {{0, 0, 0}, {1, 0, 0}, {0, 0, 1}, {1, 0, 1}};
    static const uint16_t TRIANGLES[][3] = {{0, 1, 2}, {1, 3, 2}};
    CollisionMesh mesh{};
    mesh.name = "test/Floor";
    mesh.vertices = VERTICES;
    mesh.vertexCount = 4;
    mesh.triangles = TRIANGLES;
    mesh.triangleCount = 2;
    Shapes s;
    s.area.visible = false;
    s.body.shape = CollisionShape3D::Mesh;
    CHECK(s.lines().empty()); // no mesh chosen
    s.body.collisionMesh = &mesh;
    CHECK(s.lines().size() == 5);
}
