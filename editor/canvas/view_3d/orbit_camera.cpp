#include "editor/canvas/view_3d/orbit_camera.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float PI = 3.14159265358979f;
constexpr float TURN_PER_PIXEL = 0.006f; // radians a pixel of mouse movement turns the view

fx12 toFx(float v) { return fx12::fromRaw(int32_t(std::lround(double(v) * 4096.0))); }
Vector3 toFx(Vec3f v) { return {toFx(v.x), toFx(v.y), toFx(v.z)}; }

float halfFovTangent() { return std::tan(OrbitCamera::FOV_DEGREES * PI / 360.0f); }

} // namespace

OrbitAxes OrbitCamera::axes() const
{
    // back = (cos p sin y, -sin p, cos p cos y): the eye sits behind the pivot, above it when looking down.
    const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
    OrbitAxes a;
    a.back = {cp * sy, -sp, cp * cy};
    a.right = {cy, 0, -sy};
    // up = back x right (right-handed: right x up = back)
    a.up = {a.back.y * a.right.z - a.back.z * a.right.y, a.back.z * a.right.x - a.back.x * a.right.z,
            a.back.x * a.right.y - a.back.y * a.right.x};
    return a;
}

void OrbitCamera::orbit(float dx, float dy)
{
    yaw -= dx * TURN_PER_PIXEL;
    pitch = std::clamp(pitch - dy * TURN_PER_PIXEL, -MAX_PITCH, MAX_PITCH);
}

void OrbitCamera::pan(float dx, float dy, float viewHeight)
{
    const float metresPerPixel = viewHeightAtPivot() / std::max(viewHeight, 1.0f);
    const OrbitAxes a = axes();
    pivot = pivot - a.right * (dx * metresPerPixel) + a.up * (dy * metresPerPixel);
}

void OrbitCamera::zoom(float wheelSteps)
{
    distance = std::clamp(distance * std::pow(0.85f, wheelSteps), MIN_DISTANCE, MAX_DISTANCE);
}

void OrbitCamera::look(float dx, float dy)
{
    const Vec3f from = eye();
    orbit(dx, dy);
    pivot = from - axes().back * distance; // the eye stays; the pivot swings around it
}

void OrbitCamera::fly(float right, float up, float forward)
{
    const OrbitAxes a = axes();
    pivot = pivot + a.right * right + a.up * up - a.back * forward;
}

void OrbitCamera::frame(Vec3f centre, float radius)
{
    pivot = centre;
    radius = std::max(radius, 0.1f);
    distance = std::clamp(radius / std::sin(FOV_DEGREES * PI / 360.0f) * 1.1f, MIN_DISTANCE, MAX_DISTANCE);
}

void OrbitCamera::setView(OrbitView view)
{
    switch (view)
    {
    case OrbitView::Front: yaw = 0, pitch = 0; break;
    case OrbitView::Back: yaw = PI, pitch = 0; break;
    case OrbitView::Right: yaw = PI / 2, pitch = 0; break;
    case OrbitView::Left: yaw = -PI / 2, pitch = 0; break;
    case OrbitView::Top: yaw = 0, pitch = -MAX_PITCH; break;
    case OrbitView::Bottom: yaw = 0, pitch = MAX_PITCH; break;
    }
}

// As large as the view allows: the depth buffer's precision (which the grid's depth test uses) is
// spread between zNear and zFar.
float OrbitCamera::zNear() const { return std::clamp(distance / 25.0f, 0.01f, 2.0f); }
float OrbitCamera::zFar() const { return std::max(distance * 20.0f, 60.0f); }

float OrbitCamera::viewHeightAtPivot() const { return 2.0f * distance * halfFovTangent(); }

renderer_3d::ViewPoint OrbitCamera::viewPoint(int width, int height) const
{
    const OrbitAxes a = axes();
    renderer_3d::ViewPoint v;
    v.transform.basis = Basis{toFx(a.right), toFx(a.up), toFx(a.back)};
    v.transform.origin = toFx(eye());
    v.orthographic = orthogonal;
    v.zNear = toFx(zNear());
    v.zFar = toFx(zFar());
    const fx12 aspect = toFx(float(std::max(width, 1)) / float(std::max(height, 1)));
    if (orthogonal)
        v.projection = Projection::createOrthogonalAspect(toFx(viewHeightAtPivot()), aspect, v.zNear, v.zFar);
    else
        v.projection = Projection::createPerspective(int(std::lround(FOV_DEGREES / 360.0f * 32768.0f)), aspect,
                                                     v.zNear, v.zFar);
    return v;
}

float OrbitCamera::depthOf(Vec3f world) const { return -dot(world - eye(), axes().back); }

void OrbitCamera::ray(float x, float y, float width, float height, Vec3f &from, Vec3f &direction) const
{
    const OrbitAxes a = axes();
    // project()'s formula backwards: the pixel's offsets from the centre, as fractions of the half view.
    const float nx = 2 * x / std::max(width, 1.0f) - 1, ny = 1 - 2 * y / std::max(height, 1.0f);
    const float aspect = width / std::max(height, 1.0f);
    if (orthogonal)
    {
        const float halfHeight = viewHeightAtPivot() / 2;
        from = eye() + a.right * (nx * halfHeight * aspect) + a.up * (ny * halfHeight);
        direction = a.back * -1.0f;
        return;
    }
    const float t = halfFovTangent();
    const Vec3f d = a.back * -1.0f + a.right * (nx * t * aspect) + a.up * (ny * t);
    from = eye();
    direction = d * (1.0f / std::sqrt(dot(d, d)));
}

float OrbitCamera::metresPerPixel(Vec3f world, float height) const
{
    const float h = std::max(height, 1.0f);
    if (orthogonal)
        return viewHeightAtPivot() / h;
    return 2 * std::max(depthOf(world), zNear()) * halfFovTangent() / h;
}

bool OrbitCamera::project(Vec3f world, float width, float height, float &x, float &y) const
{
    const OrbitAxes a = axes();
    const Vec3f d = world - eye();
    const float depth = -dot(d, a.back);
    if (depth < zNear())
        return false;
    const float halfHeight = orthogonal ? viewHeightAtPivot() / 2 : depth * halfFovTangent();
    const float halfWidth = halfHeight * width / std::max(height, 1.0f);
    x = (dot(d, a.right) / halfWidth + 1) * width / 2;
    y = (1 - dot(d, a.up) / halfHeight) * height / 2;
    return true;
}

bool OrbitCamera::projectLine(Vec3f a, Vec3f b, float width, float height, float &x0, float &y0, float &x1,
                              float &y1, float *d0, float *d1) const
{
    const float n = zNear(), da = depthOf(a), db = depthOf(b);
    if (da < n && db < n)
        return false;
    if (da < n)
        a = a + (b - a) * ((n - da) / (db - da));
    else if (db < n)
        b = b + (a - b) * ((n - db) / (da - db));
    // Moved onto the near plane: project() takes it (depth == n, within rounding).
    const float eps = 1e-4f;
    if (depthOf(a) < n)
        a = a - axes().back * eps;
    if (depthOf(b) < n)
        b = b - axes().back * eps;
    if (d0)
        *d0 = depthOf(a);
    if (d1)
        *d1 = depthOf(b);
    return project(a, width, height, x0, y0) && project(b, width, height, x1, y1);
}
