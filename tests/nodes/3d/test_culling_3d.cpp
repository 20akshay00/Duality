// 3D-17: meshes outside the view are left out by the box test (through the tests' geometry engine model,
// host_platform's runGeometryTests), and translucent meshes are drawn after the rest, farthest first.
// Part 2: rays through screen points and picking a mesh under one.

#include "duality/core/color.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/servers/renderer_3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/render/3d/mesh.h"
#include "tests/check.h"

namespace {

struct Built
{
    uint32_t words[8192];
    GeometryCall calls[64];
    GeometryList list{words, 8192, calls, 64};
    const Node *owners[64] = {};
    ThreeDState registers;

    renderer_3d::Frame3D build(Node &root)
    {
        list.clear();
        return renderer_3d::build(root, list, registers, nullptr, renderer_3d::CallOwners{owners, 64});
    }
};

// A camera at the origin looking along -z, and a box.
struct BoxScene
{
    Node root;
    Camera3D camera;
    MeshInstance3D box;
    SceneTree tree;
    BoxScene()
    {
        box.mesh = Mesh::find("BoxMesh");
        root.addChild(camera);
        root.addChild(box);
        tree.setRoot(root);
    }
    renderer_3d::Frame3D build(Built &b)
    {
        tree.propagate();
        return b.build(root);
    }
};

} // namespace

TEST(culling_draws_a_box_in_view_and_leaves_out_one_behind_or_beside)
{
    static Built b;
    BoxScene s;
    s.box.position = {0, 0, -3};
    renderer_3d::Frame3D f = s.build(b);
    CHECK(f.culled == 0 && b.list.callCount() == 1);
    s.box.position = {0, 0, 3}; // behind the camera
    f = s.build(b);
    CHECK(f.culled == 1 && b.list.callCount() == 0);
    s.box.position = {20, 0, -3}; // far off to the right
    f = s.build(b);
    CHECK(f.culled == 1 && b.list.callCount() == 0);
    s.box.position = {0, 0, -3};
    s.camera.zFar = 2; // beyond the far plane
    f = s.build(b);
    CHECK(f.culled == 1);
}

TEST(culling_keeps_a_box_that_crosses_the_view_edge)
{
    // The box's centre is outside the view but its side is in: a corner test alone would keep it only by
    // luck; the box test sees the face.
    static Built b;
    BoxScene s;
    s.box.position = {3, 0, -3};
    s.box.scale = {4, 4, 4}; // reaches from x = 1 to 5: past the view's right edge at 75 degrees, partly in
    CHECK(s.build(b).culled == 0);
}

TEST(culling_keeps_a_box_around_the_whole_view)
{
    // The camera inside a box that encloses its whole view volume: no face is in view, so the hardware's
    // test says outside; the view-axis point decides.
    static Built b;
    BoxScene s;
    s.camera.zFar = 2;
    s.box.scale = {40, 40, 40}; // 40 m across, centred on the camera
    const renderer_3d::Frame3D f = s.build(b);
    CHECK(f.culled == 0 && b.list.callCount() == 1);

    renderer_3d::MeshMatrix m;
    const renderer_3d::CameraView view = renderer_3d::cameraView(s.camera.globalTransform());
    CHECK(renderer_3d::meshMatrix(view, s.box.globalTransform(), s.box.mesh->scaleShift, m));
    CHECK(renderer_3d::viewPointInBox(s.box.mesh->bounds, s.box.mesh->scaleShift, m, Vector3{0, 0, -1}));
    s.box.scale = {1, 1, 1};
    s.box.position = {0, 0, 3};
    s.tree.propagate();
    CHECK(renderer_3d::meshMatrix(view, s.box.globalTransform(), s.box.mesh->scaleShift, m));
    CHECK(!renderer_3d::viewPointInBox(s.box.mesh->bounds, s.box.mesh->scaleShift, m, Vector3{0, 0, -1}));
}

namespace {

constexpr Vector2 CENTRE{128, 96};

bool near(fx12 a, fx12 b, int steps) { return (a - b).raw() <= steps && (b - a).raw() <= steps; }

} // namespace

TEST(rays_through_the_screen_project_back_to_their_point)
{
    Node root;
    Camera3D camera;
    root.addChild(camera);
    SceneTree tree;
    tree.setRoot(root);
    camera.position = {1, 2, 3};
    camera.rotation = {0, 8192, 0}; // turned 90 degrees left: looks along -x
    tree.propagate();
    CHECK(camera.projectRayOrigin(CENTRE) == Vector3(1, 2, 3));
    const Vector3 ahead = camera.projectRayNormal(CENTRE);
    CHECK(near(ahead.x, -1, 8) && near(ahead.y, 0, 8) && near(ahead.z, 0, 8));

    // A point along the ray through a corner projects back to that corner.
    const Vector2 corner{32, 24}; // ndc (-0.75, 0.75)
    const Vector3 n = camera.projectRayNormal(corner);
    CHECK(near(n.length(), 1, 8));
    const Vector3 p = camera.projectRayOrigin(corner) + n * 5;
    const Vector3 seen = (camera.globalTransform().affineInverse()) * p;
    const Vector3 ndc = camera.cameraProjection().projectPoint(seen);
    CHECK(near(ndc.x, fx12(-3) / 4, 40) && near(ndc.y, fx12(3) / 4, 40));

    // Orthogonal: every ray points ahead; origins spread over the near plane.
    camera.projection = CameraProjection::Orthogonal;
    camera.size = 6; // 6 m tall, 8 m wide
    const Vector3 o = camera.projectRayOrigin(corner);
    CHECK(near(o.x, 1 - camera.zNear, 8) && near(o.y, 2 + fx12(9) / 4, 8) && near(o.z, 3 + 3, 8));
    CHECK(camera.projectRayNormal(corner) == camera.projectRayNormal(CENTRE));
}

TEST(pick_mesh_finds_the_nearest_box_under_the_point)
{
    BoxScene s;
    MeshInstance3D farBox;
    farBox.mesh = Mesh::find("BoxMesh");
    s.root.addChild(farBox);
    s.box.position = {0, 0, -3};
    farBox.position = {0, 0, -8};
    s.tree.propagate();
    CHECK(s.camera.pickMesh(CENTRE) == &s.box);
    CHECK(s.camera.pickMesh(Vector2{10, 10}) == nullptr); // beside both
    s.box.visible = false;
    s.tree.propagate();
    CHECK(s.camera.pickMesh(CENTRE) == &farBox);
    s.box.visible = true;
    s.box.layers = 2;
    s.tree.propagate();
    CHECK(s.camera.pickMesh(CENTRE, 2) == &s.box);
    CHECK(s.camera.pickMesh(CENTRE, 1) == &farBox);
    // The near box seen off-centre: the point left of the middle hits it, the far one (smaller on screen) not.
    s.box.layers = 1;
    s.box.position = {-1, 0, -3};
    s.tree.propagate();
    CHECK(s.camera.pickMesh(Vector2{80, 96}) == &s.box);
}

TEST(pick_mesh_puts_a_box_around_the_camera_behind_the_rest)
{
    BoxScene s; // s.box is the room
    s.box.scale = {40, 40, 40};
    s.camera.zFar = 10;
    s.tree.propagate();
    CHECK(s.camera.pickMesh(CENTRE) == &s.box); // nothing else: the room itself
    MeshInstance3D crate;
    crate.mesh = Mesh::find("BoxMesh");
    crate.position = {0, 0, -4};
    s.root.addChild(crate);
    s.tree.propagate();
    CHECK(s.camera.pickMesh(CENTRE) == &crate);
}

TEST(translucent_meshes_come_last_farthest_first)
{
    static Built b;
    static StandardMaterial3D glass;
    glass.albedoColor = Color(0x7FFF, 128);
    Node root;
    Camera3D camera;
    MeshInstance3D nearGlass, solid, farGlass;
    for (MeshInstance3D *m : {&nearGlass, &solid, &farGlass})
    {
        m->mesh = Mesh::find("BoxMesh");
        root.addChild(*m);
    }
    root.addChild(camera);
    nearGlass.materialOverride = &glass;
    farGlass.materialOverride = &glass;
    nearGlass.position = {-1, 0, -3};
    solid.position = {0, 0, -4};
    farGlass.position = {1, 0, -6};
    SceneTree tree;
    tree.setRoot(root);
    tree.propagate();
    const renderer_3d::Frame3D f = b.build(root);
    CHECK(f.translucent);
    CHECK(b.list.callCount() == 3);
    CHECK(b.owners[0] == &solid && b.owners[1] == &farGlass && b.owners[2] == &nearGlass);

    nearGlass.materialOverride = nullptr;
    farGlass.materialOverride = nullptr;
    CHECK(!b.build(root).translucent);
    CHECK(b.owners[0] == &nearGlass); // tree order again
}
