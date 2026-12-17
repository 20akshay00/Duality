// ScreenAnchor2D (nodes/gui/screen_anchor2d.h) and Camera3D::unprojectPosition: an anchor takes its
// target's place on the screen in the same frame, stays inside the edges when asked, and hides while a
// 3D target is behind the camera.

#include "duality/nodes/2d/canvas/camera2d.h"
#include "duality/nodes/2d/canvas/canvas_layer.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/gui/screen_anchor2d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "tests/check.h"

namespace {

bool near(fx12 a, fx12 b, fx12 within) { return a - b <= within && b - a <= within; }

} // namespace

TEST(unproject_position_is_the_way_back_from_a_ray)
{
    Node root;
    Camera3D camera;
    root.addChild(camera);
    SceneTree tree;
    tree.setRoot(root);
    camera.position = {1, 2, 3};
    camera.rotation = {0, 8192, 0}; // looks along -x
    tree.propagate();
    for (CameraProjection projection : {CameraProjection::Perspective, CameraProjection::Orthogonal})
    {
        camera.projection = projection;
        camera.size = 6;
        for (Vector2 point : {Vector2{128, 96}, Vector2{32, 24}, Vector2{250, 180}})
        {
            const Vector3 p = camera.projectRayOrigin(point) + camera.projectRayNormal(point) * 5;
            CHECK(!camera.isPositionBehind(p));
            const Vector2 back = camera.unprojectPosition(p);
            CHECK(near(back.x, point.x, fx12(1) / 2) && near(back.y, point.y, fx12(1) / 2));
        }
    }
    CHECK(camera.isPositionBehind({5, 2, 3})); // behind: it looks along -x
    tree.unload();
}

TEST(screen_anchor_takes_a_2d_targets_place_the_same_frame)
{
    SceneTree tree;
    Node2D root, hero;
    ScreenAnchor2D anchor;
    Node2D bubble;
    hero.setName("Hero");
    root.addChild(hero);
    root.addChild(anchor);
    anchor.addChild(bubble);
    bubble.position = {0, -8};
    anchor.target.setPath("../Hero");
    anchor.offset = {0, -20};
    tree.setRoot(root);
    anchor.target.resolve(anchor);
    const ScreenLayout layout;
    hero.position = {100, 300}; // on the bottom screen (world y 256..447)
    tree.propagate();
    tree.updateCameras(layout);
    CHECK(anchor.globalPosition() == (Vector2{100, 280}));
    CHECK(bubble.globalPosition() == (Vector2{100, 272})); // its child moved this frame too

    // Kept inside the bottom screen's edges.
    anchor.keepOnScreen = true;
    anchor.screenMargin = {30, 10};
    hero.position = {250, 270};
    tree.propagate();
    tree.updateCameras(layout);
    CHECK(anchor.globalPosition() == (Vector2{226, 256 + 10}));
    tree.unload();
}

TEST(screen_anchor_follows_a_3d_target_and_hides_behind_the_camera)
{
    SceneTree tree;
    Node root;
    Camera3D camera;
    Node3D head;
    CanvasLayer hud;
    ScreenAnchor2D anchor;
    head.setName("Head");
    root.addChild(camera);
    root.addChild(head);
    root.addChild(hud);
    hud.addChild(anchor);
    anchor.target.setPath("../../Head");
    tree.setRoot(root);
    anchor.target.resolve(anchor);
    camera.setCurrent(true);
    const ScreenLayout layout;
    head.position = {0, 0, -5}; // straight ahead: the screen's centre
    tree.propagate();
    tree.updateCameras(layout);
    CHECK(near(anchor.globalPosition().x, 128, 1) && near(anchor.globalPosition().y, 96, 1));
    CHECK(anchor.visible);

    head.position = {0, 0, 5}; // behind
    tree.propagate();
    tree.updateCameras(layout);
    CHECK(!anchor.visible);
    head.position = {0, 0, -5};
    tree.propagate();
    tree.updateCameras(layout);
    CHECK(anchor.visible);
    tree.unload();
}
