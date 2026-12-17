// Tests for SpringArm3D: its child at the arm's end, pulled in by a wall, the excluded body, the eased
// return, and a parent moved in process() taken the same frame.

#include "duality/nodes/3d/physics/character_body3d.h"
#include "duality/nodes/3d/physics/spring_arm3d.h"
#include "duality/nodes/3d/physics/static_body3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

namespace {

bool near(fx12 a, fx12 b, int tolerance) { return (a - b).raw() <= tolerance && (b - a).raw() <= tolerance; }
bool near(Vector3 a, Vector3 b, int tolerance)
{
    return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance) && near(a.z, b.z, tolerance);
}
constexpr int MM = 4096 / 500; // within 2 mm

// root > Rig > Arm (4 m along +z, stopping 0.25 m short) > Camera; a wall 0.5 m thick across z = 2 .. 3 when
// placed; the player, a ball round the arm's start.
struct Rig
{
    Node3D root, rig;
    SpringArm3D arm;
    Node3D camera;
    StaticBody3D wall;
    CharacterBody3D player;
    SceneTree tree;

    Rig()
    {
        arm.springLength = 4;
        arm.margin = 0.25;
        camera.rotation.x = 1000; // binary radians
        wall.shape = CollisionShape3D::Box;
        wall.halfSize = {4, 4, 0.5};
        wall.position = {0, 0, 50}; // out of the way until a test moves it
        player.shape = CollisionShape3D::Sphere;
        player.radius = 0.5;
        root.addChild(wall);
        root.addChild(player);
        root.addChild(rig);
        rig.addChild(arm);
        arm.addChild(camera);
        tree.setRoot(root);
    }

    void frame() // the frame's transform pass, then the overlap pass (the order app.cpp uses)
    {
        tree.propagate();
        tree.physics3d().update();
    }
};

} // namespace

TEST(spring_arm3d_holds_its_child_at_the_end)
{
    Rig r;
    r.frame();
    CHECK(near(r.arm.currentLength(), 4, MM)); // the player ball round its start doesn't stop the ray
    CHECK(near(r.camera.position, {0, 0, 4}, MM));
    CHECK(near(r.camera.globalPosition(), {0, 0, 4}, MM));
    CHECK(r.camera.rotation.x == 1000); // its rotation is its own
}

TEST(spring_arm3d_pulled_in_by_a_wall)
{
    Rig r;
    r.wall.position = {0, 0, 2.5}; // near face at z = 2
    r.frame();                     // the overlap pass places the wall
    r.frame();
    CHECK(near(r.arm.currentLength(), 1.75, MM)); // 0.25 short of the face
    CHECK(near(r.camera.globalPosition(), {0, 0, 1.75}, MM));

    r.arm.mask = 2; // the wall is on layer 1 only
    r.frame();
    CHECK(near(r.arm.currentLength(), 4, MM)); // back at once (extendEase 1)
}

TEST(spring_arm3d_excluded_body)
{
    Rig r;
    r.player.position = {0, 0, 1}; // a ball across the arm, not round its start
    r.frame();
    r.frame();
    CHECK(near(r.arm.currentLength(), 0.25, MM)); // 0.25 short of the player's near side at z = 0.5

    r.arm.exclude.setPath("../../Player");
    r.player.setName("Player");
    r.arm.exclude.resolve(r.arm);
    r.frame();
    CHECK(near(r.arm.currentLength(), 4, MM));
}

TEST(spring_arm3d_in_at_once_out_eased)
{
    Rig r;
    r.arm.extendEase = 0.5;
    r.wall.position = {0, 0, 2.5};
    r.frame();
    r.frame();
    CHECK(near(r.arm.currentLength(), 1.75, MM)); // in at once
    r.wall.position = {0, 0, 50};
    r.frame(); // the arm still sees the wall where the last overlap pass left it
    r.frame();
    CHECK(near(r.arm.currentLength(), 2.875, MM)); // half the way out
    r.frame();
    CHECK(near(r.arm.currentLength(), 3.4375, MM));
}

TEST(spring_arm3d_takes_this_frames_parent)
{
    Rig r;
    r.wall.position = {0, 0, 2.5};
    r.frame();
    r.rig.rotation.y = 16384; // half a turn, in process(): now the arm points along -z, away from the wall
    r.frame();
    CHECK(near(r.arm.currentLength(), 4, MM));
    CHECK(near(r.camera.globalPosition(), {0, 0, -4}, MM * 2));
}
