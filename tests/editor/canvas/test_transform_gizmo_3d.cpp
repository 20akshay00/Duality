// Tests for the 3D view's move / rotate / scale handles (editor/canvas/view_3d/transform_gizmo_3d.h).

#include "editor/canvas/view_3d/transform_gizmo_3d.h"
#include "tests/check.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float W = 400, H = 300;

bool near(float a, float b, float tolerance = 1e-3f) { return std::fabs(a - b) < tolerance; }
bool near(Vec3f a, Vec3f b, float tolerance = 1e-3f)
{
    return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance) && near(a.z, b.z, tolerance);
}
bool near(const Matrix3f &a, const Matrix3f &b, float tolerance = 1e-4f)
{
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            if (!near(a.m[i][j], b.m[i][j], tolerance))
                return false;
    return true;
}

// Looking along -z at the origin from 10 m away.
OrbitCamera front(bool orthogonal = false)
{
    OrbitCamera c;
    c.pivot = {0, 0, 0};
    c.distance = 10;
    c.setView(OrbitView::Front);
    c.orthogonal = orthogonal;
    return c;
}

CanvasPoint onScreen(const OrbitCamera &c, Vec3f p)
{
    CanvasPoint s;
    c.project(p, W, H, s.x, s.y);
    return s;
}

bool has(const std::vector<GizmoShape> &shapes, Gizmo3DHandle h)
{
    return std::any_of(shapes.begin(), shapes.end(), [&](const GizmoShape &s) { return s.handle == h; });
}

// A drag of `handle` from one world point's place on the screen to another's.
Transform3DValues dragBetween(TransformGizmo3D &g, Gizmo3DHandle handle, const OrbitCamera &c, Vec3f a, Vec3f b,
                              Snap3D snap = {false})
{
    g.begin(handle, false, c, W, H, onScreen(c, a));
    const Transform3DValues v = g.drag(c, W, H, onScreen(c, b), snap);
    g.end();
    return v;
}

} // namespace

TEST(orbit_camera_ray_goes_through_the_projected_point)
{
    for (bool ortho : {false, true})
    {
        OrbitCamera c;
        c.pivot = {1, 0.5f, -2};
        c.orthogonal = ortho;
        const Vec3f p{1.7f, 0.2f, -1.4f};
        float x, y;
        CHECK(c.project(p, W, H, x, y));
        Vec3f from, direction;
        c.ray(x, y, W, H, from, direction);
        CHECK(near(dot(direction, direction), 1));
        // The point is on the ray: its offset from the start is along the direction.
        const Vec3f d = p - from;
        const float along = dot(d, direction);
        CHECK(along > 0);
        CHECK(near(d, direction * along, 2e-3f));
    }
}

TEST(orbit_camera_metres_per_pixel_spans_the_view)
{
    OrbitCamera c = front();
    // At the pivot the view is viewHeightAtPivot high.
    CHECK(near(c.metresPerPixel({0, 0, 0}, H) * H, c.viewHeightAtPivot()));
    // Twice as far: twice as many metres a pixel.
    CHECK(near(c.metresPerPixel({0, 0, -10}, H), 2 * c.metresPerPixel({0, 0, 0}, H)));
}

TEST(gizmo_euler_angles_round_trip)
{
    for (Vec3f e : {Vec3f{0, 0, 0}, Vec3f{-40, 30, 0}, Vec3f{10, -170, 45}, Vec3f{89, 12, -33}, Vec3f{-60, 135, 179}})
    {
        const Matrix3f m = Matrix3f::fromEulerDegrees(e);
        CHECK(near(m.eulerDegrees(), e, 1e-2f));
        CHECK(near(Matrix3f::fromEulerDegrees(m.eulerDegrees()), m));
    }
    // Straight down: z folds into y, the matrix stays the same.
    const Matrix3f down = Matrix3f::fromEulerDegrees({-90, 20, 30});
    CHECK(near(down.eulerDegrees().z, 0));
    CHECK(near(Matrix3f::fromEulerDegrees(down.eulerDegrees()), down, 1e-3f));
}

TEST(gizmo_euler_order_is_yxz_like_the_engine)
{
    // Basis::fromEuler: positive x tilts -z up, positive y turns -z to -x, positive z turns +x to +y.
    CHECK(near(Matrix3f::fromEulerDegrees({90, 0, 0}) * Vec3f{0, 0, -1}, {0, 1, 0}));
    CHECK(near(Matrix3f::fromEulerDegrees({0, 90, 0}) * Vec3f{0, 0, -1}, {-1, 0, 0}));
    CHECK(near(Matrix3f::fromEulerDegrees({0, 0, 90}) * Vec3f{1, 0, 0}, {0, 1, 0}));
    CHECK(near(Matrix3f::fromAxisAngle({0, 1, 0}, 90), Matrix3f::fromEulerDegrees({0, 90, 0})));
    const Matrix3f m = Matrix3f::fromEulerDegrees({20, 30, 40});
    const Matrix3f scaled = m * Matrix3f::fromColumns({2, 0, 0}, {0, 0.5f, 0}, {0, 0, 3});
    CHECK(near(scaled * scaled.inverse(), Matrix3f{}));
}

TEST(gizmo_move_along_an_axis_follows_the_cursor)
{
    const OrbitCamera c = front();
    TransformGizmo3D g;
    g.place({}, {});
    CHECK(near(dragBetween(g, Gizmo3DHandle::MoveX, c, {1, 0, 0}, {3.3f, 0, 0}).position, {2.3f, 0, 0}, 2e-3f));
    // Snapped: what the drag adds, in whole metres.
    CHECK(near(dragBetween(g, Gizmo3DHandle::MoveX, c, {1, 0, 0}, {3.3f, 0.4f, 0}, {}).position, {2, 0, 0}));
    // Off the grid stays off it by as much.
    g.place({}, {{0.5f, 0, 0}, {}, {1, 1, 1}});
    CHECK(near(dragBetween(g, Gizmo3DHandle::MoveY, c, {0.5f, 1, 0}, {0.5f, 2.2f, 0}, {}).position, {0.5f, 1, 0}));
}

TEST(gizmo_move_across_a_plane)
{
    const OrbitCamera c = front();
    TransformGizmo3D g;
    g.place({}, {});
    const Transform3DValues v = dragBetween(g, Gizmo3DHandle::MoveXY, c, {0.3f, 0.3f, 0}, {1.8f, -0.7f, 0});
    CHECK(near(v.position, {1.5f, -1, 0}, 2e-3f));
}

TEST(gizmo_move_goes_through_the_parent)
{
    // A parent turned a quarter about y and scaled 2: a world move of 2 along x is 1 along its +z.
    Affine3f parent = Affine3f::of({{5, 0, 0}, {0, 90, 0}, {2, 2, 2}});
    const OrbitCamera c = front();
    TransformGizmo3D g;
    g.place(parent, {});
    const Transform3DValues v = dragBetween(g, Gizmo3DHandle::MoveX, c, {6, 0, 0}, {8, 0, 0});
    CHECK(near(v.position, {0, 0, 1}, 2e-3f));
}

TEST(gizmo_rotate_follows_the_cursor_around_the_centre)
{
    const OrbitCamera c = front();
    TransformGizmo3D g;
    g.place({}, {});
    const CanvasPoint o = onScreen(c, {0, 0, 0});
    // z faces the viewer: a quarter turn counter-clockwise on the screen is +90 about z.
    g.begin(Gizmo3DHandle::RotateZ, false, c, W, H, {o.x + 50, o.y});
    g.drag(c, W, H, {o.x + 40, o.y - 30}, {});
    Transform3DValues v = g.drag(c, W, H, {o.x, o.y - 50}, {});
    CHECK(near(v.rotation, {0, 0, 90}));
    // Snapped to 15 degree steps; unsnapped it is the cursor's angle.
    v = g.drag(c, W, H, {o.x + 50 * std::cos(0.5f), o.y - 50 * std::sin(0.5f)}, {});
    CHECK(near(v.rotation.z, 30));
    v = g.drag(c, W, H, {o.x + 50 * std::cos(0.5f), o.y - 50 * std::sin(0.5f)}, {false});
    CHECK(near(v.rotation.z, 28.65f, 0.02f));
    g.end();
    // The view ring turns about the line of sight: here the same as z.
    g.begin(Gizmo3DHandle::RotateView, false, c, W, H, {o.x + 50, o.y});
    CHECK(near(g.drag(c, W, H, {o.x, o.y - 50}, {}).rotation, {0, 0, 90}));
}

TEST(gizmo_rotate_about_the_world_axis_keeps_the_nodes_own_turn)
{
    // A node already turned 30 about y, turned 90 about the world's z: R = Rz(90) * Ry(30).
    const OrbitCamera c = front();
    TransformGizmo3D g;
    g.place({}, {{}, {0, 30, 0}, {1, 1, 1}});
    const CanvasPoint o = onScreen(c, {0, 0, 0});
    g.begin(Gizmo3DHandle::RotateZ, false, c, W, H, {o.x + 50, o.y});
    const Transform3DValues v = g.drag(c, W, H, {o.x, o.y - 50}, {});
    const Matrix3f want = Matrix3f::fromAxisAngle({0, 0, 1}, 90) * Matrix3f::fromEulerDegrees({0, 30, 0});
    CHECK(near(Matrix3f::fromEulerDegrees(v.rotation), want, 1e-3f));
}

TEST(gizmo_scale_an_axis_and_all)
{
    const OrbitCamera c = front();
    TransformGizmo3D g;
    g.place({}, {});
    CHECK(near(dragBetween(g, Gizmo3DHandle::ScaleX, c, {1, 0, 0}, {2, 0.2f, 0}, {}).scale, {2, 1, 1}));
    CHECK(near(dragBetween(g, Gizmo3DHandle::ScaleY, c, {0, 1, 0}, {0, 1.37f, 0}).scale, {1, 1.37f, 1}, 2e-3f));
    // Snapped to 10 % of the start.
    CHECK(near(dragBetween(g, Gizmo3DHandle::ScaleY, c, {0, 1, 0}, {0, 1.37f, 0}, {}).scale, {1, 1.4f, 1}));
    const CanvasPoint o = onScreen(c, {0, 0, 0});
    g.begin(Gizmo3DHandle::ScaleAll, false, c, W, H, {o.x + 20, o.y});
    CHECK(near(g.drag(c, W, H, {o.x + 30, o.y}, {}).scale, {1.5f, 1.5f, 1.5f}));
    // Never through zero.
    CHECK(g.drag(c, W, H, o, {false}).scale.x > 0);
}

TEST(gizmo_handles_seen_end_on_are_left_out)
{
    const OrbitCamera c = front();
    TransformGizmo3D g;
    g.place({}, {});
    const std::vector<GizmoShape> move = g.shapes(Gizmo3DTool::Move, false, c, W, H, 80);
    CHECK(has(move, Gizmo3DHandle::MoveX) && has(move, Gizmo3DHandle::MoveY));
    CHECK(!has(move, Gizmo3DHandle::MoveZ));                                  // at the viewer
    CHECK(has(move, Gizmo3DHandle::MoveXY));                                  // faces the viewer
    CHECK(!has(move, Gizmo3DHandle::MoveYZ) && !has(move, Gizmo3DHandle::MoveXZ)); // edge on
    const std::vector<GizmoShape> rotate = g.shapes(Gizmo3DTool::Rotate, false, c, W, H, 80);
    CHECK(has(rotate, Gizmo3DHandle::RotateZ) && has(rotate, Gizmo3DHandle::RotateView));
    const std::vector<GizmoShape> scale = g.shapes(Gizmo3DTool::Scale, false, c, W, H, 80);
    CHECK(has(scale, Gizmo3DHandle::ScaleAll) && has(scale, Gizmo3DHandle::ScaleX));
}

TEST(gizmo_pick_finds_the_handle_under_the_cursor)
{
    const OrbitCamera c = front();
    TransformGizmo3D g;
    g.place({}, {});
    const std::vector<GizmoShape> move = g.shapes(Gizmo3DTool::Move, false, c, W, H, 80);
    const CanvasPoint o = onScreen(c, {0, 0, 0});
    CHECK(TransformGizmo3D::pick(move, {o.x + 79, o.y + 2}) == Gizmo3DHandle::MoveX); // the arrow's head
    CHECK(TransformGizmo3D::pick(move, {o.x + 2, o.y - 60}) == Gizmo3DHandle::MoveY);
    CHECK(TransformGizmo3D::pick(move, {o.x + 28, o.y - 28}) == Gizmo3DHandle::MoveXY); // the square
    CHECK(TransformGizmo3D::pick(move, {o.x + 60, o.y + 60}) == Gizmo3DHandle::None);
    const std::vector<GizmoShape> scale = g.shapes(Gizmo3DTool::Scale, false, c, W, H, 80);
    CHECK(TransformGizmo3D::pick(scale, o) == Gizmo3DHandle::ScaleAll);
}

TEST(gizmo_changes_name_the_step_and_write_the_files_form)
{
    const OrbitCamera c = front();
    TransformGizmo3D g;
    g.place({}, {{1, 0, 0}, {0, 0, 0}, {1, 1, 1}});
    g.begin(Gizmo3DHandle::MoveX, false, c, W, H, onScreen(c, {1.5f, 0, 0}));
    const Transform3DValues v = g.drag(c, W, H, onScreen(c, {3.5f, 0, 0}), {});
    std::string label;
    const OrderedJson changes = g.changes(v, "Crate", label);
    CHECK(label == "Move Crate");
    CHECK(changes.dump() == R"({"position":[3,0,0]})");
    CHECK(g.changes(g.startValues(), "Crate", label).empty());
    CHECK(TransformGizmo3D::rotationValue({-0.004f, 190, 12.346f}).dump() == "[0,-170,12.35]");
    CHECK(TransformGizmo3D::positionValue({0.12345f, -2, 0}).dump() == "[0.123,-2,0]");
}

TEST(gizmo_followers_move_as_far_in_the_world)
{
    const OrbitCamera c = front();
    TransformGizmo3D g;
    Transform3DValues main, other;
    other.position = {1, 0, 0};
    // The main node's parent is twice as big, the other's turned a quarter about y: 2 m along the world's x.
    const Affine3f big = Affine3f::of({{}, {}, {2, 2, 2}}), turned = Affine3f::of({{5, 0, 0}, {0, 90, 0}});
    g.place(big, main);
    g.begin(Gizmo3DHandle::MoveX, false, c, W, H, onScreen(c, {0, 0, 0}));
    const Transform3DValues now = g.drag(c, W, H, onScreen(c, {2, 0, 0}), {false});
    CHECK(near(now.position, {1, 0, 0}, 0.01f));
    const Transform3DValues moved = g.follow(turned, other, now);
    const Vec3f went = turned.apply(moved.position) - turned.apply(other.position);
    CHECK(near(went, {2, 0, 0}, 0.02f) && near(moved.rotation, other.rotation) && near(moved.scale, other.scale));
}

TEST(gizmo_followers_turn_and_scale_about_their_own_origin)
{
    const OrbitCamera c = front();
    Transform3DValues main, other;
    other.position = {3, 1, 0};
    other.rotation = {0, 90, 0};
    other.scale = {1, 2, 4};
    for (bool local : {false, true})
    {
        TransformGizmo3D g;
        g.place(Affine3f{}, main);
        // A quarter turn about z, counter-clockwise from the front.
        g.begin(Gizmo3DHandle::RotateZ, local, c, W, H, onScreen(c, {1, 0, 0}));
        const Transform3DValues now = g.drag(c, W, H, onScreen(c, {0, 1, 0}), {false});
        CHECK(near(now.rotation, {0, 0, 90}, 0.1f));
        const Transform3DValues turned = g.follow(Affine3f{}, other, now);
        CHECK(near(turned.position, other.position) && near(turned.scale, other.scale));
        const Matrix3f quarter = Matrix3f::fromEulerDegrees({0, 0, 90}), before = Matrix3f::fromEulerDegrees(other.rotation);
        // World axes: the same turn in the world. Its own axes: about its own z.
        CHECK(near(Matrix3f::fromEulerDegrees(turned.rotation), local ? before * quarter : quarter * before, 0.01f));
    }
    TransformGizmo3D g;
    g.place(Affine3f{}, main);
    g.begin(Gizmo3DHandle::ScaleX, false, c, W, H, onScreen(c, {1, 0, 0}));
    const Transform3DValues now = g.drag(c, W, H, onScreen(c, {1.5f, 0, 0}), {false});
    const Transform3DValues scaled = g.follow(Affine3f{}, other, now);
    CHECK(near(scaled.scale, {1.5f, 2, 4}, 0.02f) && near(scaled.position, other.position));
}

TEST(ground_steps_go_along_the_axis_closest_to_the_view)
{
    OrbitCamera c = front();
    CHECK(near(groundStep(c, 1, 0), {1, 0, 0}) && near(groundStep(c, 0, 1), {0, 0, -1}));
    c.setView(OrbitView::Right); // from +x: right on the screen is -z, ahead is -x
    CHECK(near(groundStep(c, 1, 0), {0, 0, -1}) && near(groundStep(c, 0, 1), {-1, 0, 0}));
    c.setView(OrbitView::Back);
    CHECK(near(groundStep(c, 1, 0), {-1, 0, 0}) && near(groundStep(c, 0, 1), {0, 0, 1}));
    c.setView(OrbitView::Top); // up on the screen is -z
    CHECK(near(groundStep(c, 1, 0), {1, 0, 0}) && near(groundStep(c, 0, 1), {0, 0, -1}));
    c.yaw = 0.6f; // a little off the axes
    CHECK(near(groundStep(c, -1, 0), {-1, 0, 0}));
}
