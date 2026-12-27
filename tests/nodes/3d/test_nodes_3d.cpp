// Tests for the 3D nodes (Node3D, Camera3D, MeshInstance3D), the built-in meshes, their scene-file
// properties, and the 3D renderer's command list, run through the PC's model of the geometry engine
// (which polygons it keeps shows the meshes' winding and the camera-relative matrices).

#include "duality/asset_pipeline/scenes/scene_writer.h"
#include "duality/core/math/linalg/projection.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/directional_light3d.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/3d/sub_viewport.h"
#include "duality/nodes/servers/renderer_3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/tree/tween.h"
#include "duality/platform/display_state.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/pc/ds_display/geometry_engine.h"
#include "duality/render/3d/mesh.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cstdlib>
#include <vector>

namespace {

constexpr int QUARTER_TURN = 8192; // binary radians

bool near(fx12 a, fx12 b, int raw = 2) { return std::abs(a.raw() - b.raw()) <= raw; }
bool near(Vector3 a, Vector3 b, int raw = 2) { return near(a.x, b.x, raw) && near(a.y, b.y, raw) && near(a.z, b.z, raw); }

// The tree's 3D picture, through the geometry engine: the polygons it keeps.
struct Drawn
{
    uint32_t words[8192];
    GeometryCall calls[64];
    GeometryList list{words, 8192, calls, 64};
    GeometryEngine engine;
    ThreeDState registers;

    const PolygonList &draw(Node &root)
    {
        list.clear();
        renderer_3d::build(root, list, registers);
        list.finish(GxSwap{});
        engine.run(list);
        return engine.polygons();
    }
};

} // namespace

// --- Node3D ------------------------------------------------------------------------------------

TEST(node3d_global_transform_is_the_parents_times_its_own)
{
    Node3D a, b;
    a.position = {1, 2, 3};
    a.rotation.y = QUARTER_TURN; // a quarter turn left: its forward (-z) becomes -x
    b.position = {0, 0, -2};
    a.addChild(b);
    SceneTree tree;
    tree.setRoot(a);
    tree.propagate();
    CHECK(near(b.globalPosition(), Vector3{-1, 2, 3}));
    CHECK(near(b.globalTransform().basis.z, Vector3{1, 0, 0})); // its back (+z) points +x
}

TEST(node3d_parent_is_the_nearest_3d_ancestor)
{
    // A 2D node between two 3D ones passes the 3D transform through, as a plain Node does.
    Node3D top, bottom;
    Node2D middle;
    middle.position = {100, 100};
    top.position = {5, 0, 0};
    top.scale = {2, 2, 2};
    bottom.position = {1, 0, 0};
    top.addChild(middle);
    middle.addChild(bottom);
    SceneTree tree;
    tree.setRoot(top);
    tree.propagate();
    CHECK(bottom.globalPosition() == (Vector3{7, 0, 0}));
    CHECK(&bottom.parentTransform() == &top.globalTransform());
}

TEST(node3d_visibility_is_inherited)
{
    Node3D a, b;
    a.addChild(b);
    SceneTree tree;
    tree.setRoot(a);
    a.visible = false;
    tree.propagate();
    CHECK(!a.isVisibleInTree() && !b.isVisibleInTree());
    a.visible = true;
    tree.propagate();
    CHECK(b.isVisibleInTree());
}

TEST(node3d_a_moved_parent_moves_its_children_and_a_still_one_keeps_its_stamp)
{
    Node3D a, b, c;
    b.position = {0, 0, -2};
    c.position = {1, 0, 0};
    a.addChild(b);
    b.addChild(c);
    SceneTree tree;
    tree.setRoot(a);
    tree.propagate();
    const uint32_t stampA = a.transformStamp(), stampB = b.transformStamp(), stampC = c.transformStamp();
    CHECK(stampA != 0 && stampB != 0 && stampC != 0);

    tree.propagate(); // nothing moved: nothing is rebuilt
    CHECK(a.transformStamp() == stampA && b.transformStamp() == stampB && c.transformStamp() == stampC);

    a.position.x = 3; // the grandchild follows, through a child that didn't move itself
    tree.propagate();
    CHECK(b.transformStamp() != stampB && c.transformStamp() != stampC);
    CHECK(c.globalPosition() == (Vector3{4, 0, -2}));

    c.rotation.y = QUARTER_TURN; // a rotation alone is a change too
    const uint32_t stampB2 = b.transformStamp();
    tree.propagate();
    CHECK(b.transformStamp() == stampB2);
    CHECK(near(c.globalTransform().basis.z, Vector3{1, 0, 0}));
    c.scale = {2, 2, 2};
    tree.propagate();
    CHECK(near(c.globalTransform().basis.x.length(), fx12(2), 8));
}

TEST(node3d_reparented_takes_its_new_parents_transform)
{
    // Moved under a parent that stood still the whole time: its global transform must still change.
    Node root;
    Node3D left, right, child;
    left.position = {-5, 0, 0};
    right.position = {5, 0, 0};
    root.addChild(left);
    root.addChild(right);
    left.addChild(child);
    SceneTree tree;
    tree.setRoot(root);
    tree.propagate();
    CHECK(child.globalPosition() == (Vector3{-5, 0, 0}));
    left.removeChild(child);
    right.addChild(child);
    tree.propagate();
    CHECK(child.globalPosition() == (Vector3{5, 0, 0}));
    right.removeChild(child);
    root.addChild(child); // no 3D parent: its own transform
    tree.propagate();
    CHECK(child.globalPosition() == (Vector3{0, 0, 0}));
    root.removeChild(child);
}

TEST(node3d_tweened_position_reaches_the_global_transform)
{
    host_platform::reset();
    Node3D a, b;
    a.addChild(b);
    SceneTree tree;
    tree.setRoot(a);
    tree.propagate();
    a.createTween().tweenProperty(a, "position", Vector3{4, 0, 0}, 4);
    tweens::update();
    tree.propagate();
    CHECK(b.globalPosition() == (Vector3{1, 0, 0}));
    tweens::update();
    tree.propagate();
    CHECK(b.globalPosition() == (Vector3{2, 0, 0}));
}

TEST(node3d_look_at_points_forward_at_the_target)
{
    Node3D parent, eye;
    parent.rotation.y = QUARTER_TURN; // the parent's turn is undone: the look is in world terms
    eye.position = {0, 0, 0};
    parent.addChild(eye);
    SceneTree tree;
    tree.setRoot(parent);
    tree.propagate();
    eye.lookAt(Vector3{0, 0, -10});
    tree.propagate();
    CHECK(near(-eye.globalTransform().basis.z, Vector3::FORWARD, 4));
    CHECK(near(eye.globalTransform().basis.y, Vector3::UP, 4));
}

TEST(node3d_properties_tween)
{
    host_platform::reset();
    Node3D a;
    SceneTree tree;
    tree.setRoot(a);
    a.createTween().tweenProperty(a, "position", Vector3{4, -8, 2}, 4);
    a.createTween().tweenProperty(a, "rotation", EulerAngles{0, 400, 0}, 4);
    for (int i = 0; i < 2; i++)
        tweens::update();
    CHECK(a.position == (Vector3{2, -4, 1}));
    CHECK(a.rotation == (EulerAngles{0, 200, 0}));
}

// --- Camera3D ----------------------------------------------------------------------------------

TEST(camera3d_current_is_the_marked_one_or_the_first)
{
    Node root;
    Camera3D first, second;
    root.addChild(first);
    root.addChild(second);
    SceneTree tree;
    tree.setRoot(root);
    CHECK(Camera3D::currentIn(root) == &first); // none marked
    second.setCurrent(true);
    CHECK(Camera3D::currentIn(root) == &second);
    first.setCurrent(true); // clears the other
    CHECK(first.isCurrent() && !second.isCurrent());
    CHECK(Camera3D::currentIn(root) == &first);
}

TEST(camera3d_the_last_marked_in_a_scene_wins)
{
    // Marked before entering the tree (as the loader sets them): entering clears the earlier ones.
    Node root;
    Camera3D first, second;
    first.setCurrent(true);
    second.setCurrent(true);
    root.addChild(first);
    root.addChild(second);
    SceneTree tree;
    tree.setRoot(root);
    CHECK(!first.isCurrent() && second.isCurrent());
}

// --- Built-in meshes ---------------------------------------------------------------------------

TEST(mesh_built_ins_by_name)
{
    CHECK(Mesh::count() == 4);
    const Mesh *box = Mesh::find("BoxMesh");
    CHECK(box && box->polygons == 6 && box->vertices == 24 && box->scaleShift == 0);
    CHECK(Mesh::find(core::hashName("SphereMesh")) == Mesh::find("SphereMesh"));
    CHECK(Mesh::find("PlaneMesh")->polygons == 1);
    CHECK(Mesh::find("CylinderMesh")->bounds.size == (Vector3{1, 2, 1}));
    CHECK(!Mesh::find("TorusMesh"));
}

TEST(geometry_list_append_packed_closes_the_open_group)
{
    // A group ending on a command without parameters (MatrixIdentity) needs its dummy word before
    // the mesh's own groups start.
    uint32_t words[64];
    GeometryList list(words, 64);
    list.matrixIdentity();
    const MeshSurface &plane = Mesh::find("PlaneMesh")->surfaces[0];
    list.appendPacked(plane.words, plane.wordCount, plane.polygons, plane.vertices);
    CHECK(list.wordCount() == 2 + plane.wordCount && words[1] == 0);
    CHECK(list.polygons() == 1 && list.vertices() == 4);
    list.color(0x7FFF); // a new group after the block
    CHECK(list.wordCount() == 2 + plane.wordCount + 2);
}

TEST(tree_counts_its_3d_nodes)
{
    // SceneStage leaves out the 3D pass of a tree without any.
    Node2D root;
    SceneTree tree;
    tree.setRoot(root);
    CHECK(tree.nodes3D() == 0 && tree.subViewports() == 0);
    Node3D place;
    Camera3D camera; // a type derived from Node3D counts
    Node2D sprite;
    SubViewport viewport;
    place.addChild(camera);
    place.addChild(sprite);
    root.addChild(place);
    root.addChild(viewport);
    CHECK(tree.nodes3D() == 2 && tree.subViewports() == 1);
    root.removeChild(place); // with what is under it
    CHECK(tree.nodes3D() == 0 && tree.subViewports() == 1);
    root.removeChild(viewport);
    CHECK(tree.subViewports() == 0);
}

TEST(geometry_list_coloured_quad_writes_what_nine_adds_write)
{
    // From every slot of an open group, and after a group ending without parameters (MatrixIdentity).
    const int32_t s16[4] = {0, 128, 128, 0}, t16[4] = {0, 0, 128, 128};
    uint32_t st[4];
    for (int k = 0; k < 4; k++)
        st[k] = gxTexCoord(s16[k], t16[k]);
    const uint32_t corners[8] = {gxVertex16XY(-100, 100), gxVertex16Z(-50), gxVertex16XY(100, 100), gxVertex16Z(-50),
                                 gxVertex16XY(100, -100), gxVertex16Z(-50), gxVertex16XY(-100, -100), gxVertex16Z(-50)};
    for (int run = 0; run < 10; run++)
    {
        const int before = run % 5;
        const uint32_t attributes = 0x3F1F00C0; // the second five runs: a quad with attributes of its own
        uint32_t wordsA[64] = {}, wordsB[64] = {};
        GeometryList a(wordsA, 64), b(wordsB, 64);
        for (GeometryList *list : {&a, &b})
        {
            if (before == 4)
                list->matrixIdentity();
            list->begin(GxPrimitive::Quads);
            for (int i = 0; i < before && i < 3; i++)
                list->textureImage(0);
        }
        for (int quad = 0; quad < 2; quad++)
        {
            a.colouredQuad(0xFFFF, st, corners, run >= 5 ? &attributes : nullptr); // the top bit isn't a colour's
            if (run >= 5)
            {
                b.add(GxCommand::PolygonAttributes, &attributes);
                b.begin(GxPrimitive::Quads);
            }
            b.color(0xFFFF);
            for (int k = 0; k < 4; k++)
            {
                b.texCoord(s16[k], t16[k]);
                b.add(GxCommand::Vertex16, &corners[2 * k]);
            }
        }
        a.end();
        b.end();
        CHECK(a.wordCount() == b.wordCount() && a.vertices() == b.vertices() && a.polygons() == b.polygons() &&
              a.commands() == b.commands());
        bool same = true;
        for (int i = 0; i < a.wordCount(); i++)
            same = same && wordsA[i] == wordsB[i];
        CHECK(same);
    }
}

TEST(a_called_mesh_draws_as_a_copied_one)
{
    // The same frame twice: meshes copied into the list, then sent from where they are. The
    // geometry engine must keep the same polygons (it sees the same commands, by segments).
    static uint32_t copiedWords[8192], calledWords[512];
    GeometryCall calls[8];
    GeometryList copied(copiedWords, 8192), called(calledWords, 512, calls, 8);
    static GeometryEngine copiedEngine, calledEngine;
    const char *const NAMES[] = {"SphereMesh", "CylinderMesh", "BoxMesh"};
    for (GeometryList *list : {&copied, &called})
    {
        list->matrixMode(GxMatrixMode::Projection);
        list->matrixLoad(Projection::createPerspective(QUARTER_TURN / 2, fx12(4) / 3, fx12(1) / 10, fx12(50)).toGx());
        list->matrixMode(GxMatrixMode::PositionVector);
        list->polygonAttributes({}); // front faces (latched at each Begin)
        for (int i = 0; i < 3; i++)
        {
            const MeshSurface &mesh = Mesh::find(NAMES[i])->surfaces[0];
            list->matrixIdentity();
            list->matrixTranslate(Vector3{i - 1, 0, -3});
            list->color(uint16_t(0x1F << (5 * i)));
            if (list == &copied)
                list->appendPacked(mesh.words, mesh.wordCount, mesh.polygons, mesh.vertices);
            else
                list->callPacked(mesh.words, mesh.wordCount, mesh.polygons, mesh.vertices);
        }
        list->finish(GxSwap{});
    }
    CHECK(called.callCount() == 3 && called.wordsSent() == copied.wordCount());
    CHECK(called.polygons() == copied.polygons() && called.vertices() == copied.vertices());
    copiedEngine.run(copied);
    calledEngine.run(called);
    const PolygonList &a = copiedEngine.polygons(), &b = calledEngine.polygons();
    CHECK(a.polygonCount > 50 && a.polygonCount == b.polygonCount && a.vertexCount == b.vertexCount);
    bool same = true;
    for (int i = 0; i < a.vertexCount; i++)
        same = same && a.vertices[i] == b.vertices[i];
    for (int i = 0; i < a.polygonCount; i++)
        same = same && a.polygons[i].vertexCount == b.polygons[i].vertexCount &&
               a.polygons[i].attributes == b.polygons[i].attributes;
    CHECK(same);
}

TEST(round_built_in_meshes_are_strips)
{
    // Quad strips share each band's vertices: 16 segments, 8 rings (2 caps of triangles).
    const Mesh &sphere = *Mesh::find("SphereMesh"), &cylinder = *Mesh::find("CylinderMesh");
    CHECK(sphere.polygons == 128 && sphere.vertices == 2 * 16 * 3 + 6 * 34);
    CHECK(cylinder.polygons == 48 && cylinder.vertices == 34 + 2 * 16 * 3);
}

// --- The 3D renderer ---------------------------------------------------------------------------

TEST(renderer_3d_camera_relative_matrix)
{
    // A camera far from the origin, turned a quarter left (looking along -x); a mesh 3 m in front
    // of it. Loaded: exactly 3 m ahead (0, 0, -3), unturned relative to the camera.
    Transform3D camera{Basis::fromEuler({0, QUARTER_TURN, 0}), Vector3{4000, 10, -2000}};
    Transform3D mesh{Basis::fromEuler({0, QUARTER_TURN, 0}).scaledLocal({2, 2, 2}), Vector3{3997, 10, -2000}};
    renderer_3d::MeshMatrix m;
    CHECK(renderer_3d::meshMatrix(renderer_3d::cameraView(camera), mesh, 1, m));
    CHECK(m.loaded.origin == (Vector3{0, 0, -3}));
    CHECK(near(m.loaded.basis.x, Vector3::RIGHT) && near(m.loaded.basis.z, Vector3::BACK));
    CHECK(near(m.scale, Vector3{4, 4, 4})); // its scale of 2, times 2^1
    CHECK(!renderer_3d::meshMatrix(renderer_3d::cameraView(camera),
                                   Transform3D{Basis::fromScale({1, 0, 1}), {}}, 0, m)); // flattened: not drawn
}

TEST(renderer_3d_node_matrix_follows_the_node_through_its_cached_split)
{
    // The node's split is kept between frames; each change (turn, scale, flattened and back) shows.
    MeshInstance3D node;
    SceneTree tree;
    tree.setRoot(node);
    const renderer_3d::CameraView view = renderer_3d::cameraView(Transform3D{Basis{}, Vector3{0, 0, 5}});
    const auto sameAsUncached = [&] {
        tree.propagate();
        renderer_3d::MeshMatrix cached, direct;
        const bool drawn = renderer_3d::meshMatrix(view, node, node.drawnSplit, 0, cached);
        const bool expected = renderer_3d::meshMatrix(view, node.globalTransform(), 0, direct);
        return drawn == expected && (!drawn || (cached.loaded == direct.loaded && cached.scale == direct.scale));
    };
    CHECK(sameAsUncached());
    node.rotation.y = QUARTER_TURN;
    CHECK(sameAsUncached());
    node.scale = {2, 3, 2};
    CHECK(sameAsUncached());
    node.scale = {1, 0, 1};
    CHECK(sameAsUncached());
    node.scale = {1, 1, 1};
    CHECK(sameAsUncached());
    CHECK(node.drawnSplit.valid);
}

TEST(renderer_3d_draws_nothing_without_a_camera)
{
    Node root;
    MeshInstance3D box;
    box.mesh = Mesh::find("BoxMesh");
    root.addChild(box);
    SceneTree tree;
    tree.setRoot(root);
    tree.propagate();
    uint32_t words[64];
    GeometryList list(words, 64);
    ThreeDState registers;
    CHECK(!renderer_3d::build(root, list, registers).hasCamera);
    CHECK(list.empty());
}

TEST(renderer_3d_box_in_front_shows_its_front_face)
{
    // Seen straight on from 3 m only the +z face faces the camera; a light tilted 45 degrees down
    // reaches it at an angle, so it's lit (brighter than ambient alone, below white).
    Node root;
    Camera3D camera;
    MeshInstance3D box;
    DirectionalLight3D sun;
    sun.rotation.x = -4096; // -45 degrees: shining forward and down
    box.mesh = Mesh::find("BoxMesh");
    box.position = {0, 0, -3};
    root.addChild(camera);
    root.addChild(sun);
    root.addChild(box);
    SceneTree tree;
    tree.setRoot(root);
    tree.propagate();
    static Drawn d;
    const PolygonList &kept = d.draw(root);
    CHECK(d.list.polygons() == 6); // submitted
    CHECK(kept.polygonCount == 1 && kept.polygons[0].front);
    const GxScreenVertex &v = kept.vertices[kept.polygons[0].vertices[0]];
    CHECK(v.r > 20 && v.r < 63 && v.r == v.g && v.g == v.b);
    // Centred on the screen: its corners either side of (128, 96).
    int minX = 256, maxX = 0;
    for (int k = 0; k < kept.polygons[0].vertexCount; k++)
    {
        const GxScreenVertex &c = kept.vertices[kept.polygons[0].vertices[k]];
        minX = c.x < minX ? c.x : minX;
        maxX = c.x > maxX ? c.x : maxX;
    }
    CHECK(minX < 128 && maxX > 128 && std::abs((maxX - 128) - (128 - minX)) <= 1); // (right edges one past)

    box.rotation.y = QUARTER_TURN / 2; // turned 45 degrees: two faces
    tree.propagate();
    CHECK(d.draw(root).polygonCount == 2);
    box.visible = false;
    tree.propagate();
    CHECK(d.draw(root).polygonCount == 0);
}

TEST(renderer_3d_round_meshes_show_their_near_side)
{
    // About half of a sphere's or cylinder's polygons face the camera: the rest are culled. Each is
    // seen from a little above, so the cylinder's top shows and its bottom doesn't.
    for (const char *name : {"SphereMesh", "CylinderMesh"})
    {
        Node root;
        Camera3D camera;
        MeshInstance3D shape;
        camera.position = {0, 1, 0};
        shape.mesh = Mesh::find(name);
        shape.position = {0, 0, -5};
        root.addChild(camera);
        root.addChild(shape);
        SceneTree tree;
        tree.setRoot(root);
        tree.propagate();
        static Drawn d;
        const int kept = d.draw(root).polygonCount;
        const int all = shape.mesh->polygons;
        CHECK(kept > all / 3 && kept < all * 2 / 3);
    }
}

// --- Scene files -------------------------------------------------------------------------------

TEST(scene_file_3d_properties_load)
{
    host_platform::reset();
    SceneWriter w;
    const int root = w.addNode("Node3D", "World");
    const int cam = w.addNode("Camera3D", "Camera", root);
    const int box = w.addNode("MeshInstance3D", "Box", root);
    w.setVec3(cam, "position", Vector3{0, 2, fx12(5) / 2});
    w.setEuler(cam, "rotation", EulerAngles{-2048, 0, 0});
    w.setAngle(cam, "fov", 6372);
    w.setBool(cam, "current", true);
    w.setMesh(box, "mesh", "CylinderMesh");
    w.setEuler(box, "rotation", EulerAngles{0, -QUARTER_TURN, 0}); // wrapped to one turn
    const std::vector<uint8_t> bytes = w.bytes();
    SceneData data{"world", bytes.data(), uint32_t(bytes.size())};
    SceneTree tree;
    tree.loadScene(data);
    Camera3D *camera = tree.root()->getNode<Camera3D>("Camera");
    MeshInstance3D *shape = tree.root()->getNode<MeshInstance3D>("Box");
    CHECK(camera->position == (Vector3{0, 2, fx12(5) / 2}));
    CHECK(camera->rotation == (EulerAngles{32768 - 2048, 0, 0}));
    CHECK(camera->fov == 6372 && camera->isCurrent());
    CHECK(shape->mesh == Mesh::find("CylinderMesh"));
    CHECK(shape->rotation.y == 32768 - QUARTER_TURN);
}
