// Tests for the editor's 3D view camera (editor/canvas/view_3d/orbit_camera.h).

#include "editor/canvas/view_3d/orbit_camera.h"
#include "tests/check.h"

#include <cmath>

namespace {

bool near(float a, float b, float tolerance = 1e-3f) { return std::fabs(a - b) < tolerance; }
bool near(Vec3f a, Vec3f b, float tolerance = 1e-3f)
{
    return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance) && near(a.z, b.z, tolerance);
}
Vec3f cross(Vec3f a, Vec3f b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

} // namespace

TEST(orbit_camera_axes_are_right_handed_and_unit)
{
    OrbitCamera c;
    for (float yaw : {0.0f, 0.7f, -2.5f})
        for (float pitch : {0.0f, -0.6f, 1.2f, -OrbitCamera::MAX_PITCH})
        {
            c.yaw = yaw;
            c.pitch = pitch;
            const OrbitAxes a = c.axes();
            CHECK(near(dot(a.right, a.right), 1) && near(dot(a.up, a.up), 1) && near(dot(a.back, a.back), 1));
            CHECK(near(dot(a.right, a.up), 0) && near(dot(a.up, a.back), 0));
            CHECK(near(cross(a.right, a.up), a.back));
        }
}

TEST(orbit_camera_views_look_from_their_side)
{
    OrbitCamera c;
    c.pivot = {1, 2, 3};
    c.distance = 4;
    c.setView(OrbitView::Front);
    CHECK(near(c.eye(), Vec3f{1, 2, 7}));
    c.setView(OrbitView::Right);
    CHECK(near(c.eye(), Vec3f{5, 2, 3}));
    c.setView(OrbitView::Left);
    CHECK(near(c.eye(), Vec3f{-3, 2, 3}));
    c.setView(OrbitView::Top);
    CHECK(near(c.eye(), Vec3f{1, 6, 3}, 1e-2f));
    c.pitch = -0.5f; // looking down: the eye is above the pivot
    CHECK(c.eye().y > 2);
}

TEST(orbit_camera_projects_the_pivot_to_the_centre)
{
    OrbitCamera c;
    c.pivot = {3, -1, 2};
    float x, y;
    CHECK(c.project(c.pivot, 400, 300, x, y));
    CHECK(near(x, 200, 1e-2f) && near(y, 150, 1e-2f));
    const OrbitAxes a = c.axes();
    CHECK(c.project(c.pivot + a.right, 400, 300, x, y) && x > 200 && near(y, 150, 1e-2f));
    CHECK(c.project(c.pivot + a.up, 400, 300, x, y) && y < 150); // up is up the screen
    CHECK(!c.project(c.eye() + a.back, 400, 300, x, y));         // behind the eye
    // The top of the view at the pivot's distance: half the view height above it.
    CHECK(c.project(c.pivot + a.up * (c.viewHeightAtPivot() / 2), 400, 300, x, y) && near(y, 0, 1e-2f));
}

TEST(orbit_camera_moves_like_godots)
{
    OrbitCamera c;
    const Vec3f eye = c.eye();
    c.look(40, -10); // turning around the eye keeps it
    CHECK(near(c.eye(), eye));
    const Vec3f pivot = c.pivot;
    c.orbit(25, 5); // orbiting keeps the pivot
    CHECK(near(c.pivot, pivot));
    const float d = c.distance;
    c.zoom(1);
    CHECK(c.distance < d);
    c.zoom(-1);
    CHECK(near(c.distance, d));
    // Panning by the view's height in pixels moves the pivot by the view's height in metres, along up.
    const Vec3f up = c.axes().up;
    const float h = c.viewHeightAtPivot();
    c.pan(0, 300, 300);
    CHECK(near(c.pivot, pivot + up * h, 1e-3f));
    // Flying forward moves both.
    const Vec3f before = c.eye(), forward = c.axes().back * -1.0f;
    c.fly(0, 0, 2);
    CHECK(near(c.eye(), before + forward * 2));
}

TEST(orbit_camera_frames_a_sphere_whole)
{
    OrbitCamera c;
    c.frame({5, 0, 0}, 2);
    CHECK(near(c.pivot, Vec3f{5, 0, 0}));
    const OrbitAxes a = c.axes();
    float x, y;
    for (Vec3f edge : {a.up * 2.0f, a.up * -2.0f, a.right * 2.0f})
    {
        CHECK(c.project(c.pivot + edge, 400, 300, x, y));
        CHECK(x >= 0 && x <= 400 && y >= 0 && y <= 300);
    }
}

TEST(orbit_camera_clips_lines_at_the_near_plane)
{
    OrbitCamera c;
    const OrbitAxes a = c.axes();
    float x0, y0, x1, y1;
    // From in front of the eye to behind it: the part in front is kept.
    CHECK(c.projectLine(c.pivot, c.eye() + a.back * 5.0f + a.right, 400, 300, x0, y0, x1, y1));
    CHECK(near(x0, 200, 1e-2f));
    // Wholly behind: nothing.
    CHECK(!c.projectLine(c.eye() + a.back, c.eye() + a.back * 2.0f, 400, 300, x0, y0, x1, y1));
}

TEST(orbit_camera_hands_the_engine_its_view)
{
    OrbitCamera c;
    c.pivot = {1, 0, -2};
    const renderer_3d::ViewPoint v = c.viewPoint(640, 480);
    const Vec3f eye = c.eye();
    CHECK(std::fabs(float(v.transform.origin.x.raw()) / 4096 - eye.x) < 1e-3f);
    CHECK(std::fabs(float(v.transform.origin.z.raw()) / 4096 - eye.z) < 1e-3f);
    CHECK(std::fabs(float(v.transform.basis.z.y.raw()) / 4096 - c.axes().back.y) < 1e-3f);
    CHECK(!v.orthographic && v.zNear > 0 && v.zFar > v.zNear);
    c.orthogonal = true;
    CHECK(c.viewPoint(640, 480).orthographic);
}
