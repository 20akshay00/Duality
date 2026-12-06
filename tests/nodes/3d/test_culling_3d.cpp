// 3D-17: meshes outside the view are left out by the box test (through the tests' geometry engine model,
// host_platform's runGeometryTests), and translucent meshes are drawn after the rest, farthest first.

#include "duality/core/color.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/tree/renderer_3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "duality/platform/geometry_list.h"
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
    CHECK(renderer_3d::viewPointInBox(s.box.mesh->bounds, s.box.mesh->scaleShift, m, fx12(1)));
    s.box.scale = {1, 1, 1};
    s.box.position = {0, 0, 3};
    s.tree.propagate();
    CHECK(renderer_3d::meshMatrix(view, s.box.globalTransform(), s.box.mesh->scaleShift, m));
    CHECK(!renderer_3d::viewPointInBox(s.box.mesh->bounds, s.box.mesh->scaleShift, m, fx12(1)));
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
