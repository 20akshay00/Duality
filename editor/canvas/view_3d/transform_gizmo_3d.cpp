#include "editor/canvas/view_3d/transform_gizmo_3d.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace {

constexpr float PI = 3.14159265358979f;
constexpr float RADIANS = PI / 180.0f;

float length(Vec3f v) { return std::sqrt(dot(v, v)); }
Vec3f unit(Vec3f v, Vec3f fallback)
{
    const float l = length(v);
    return l > 1e-9f ? v * (1.0f / l) : fallback;
}
float component(Vec3f v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
void setComponent(Vec3f &v, int i, float value) { (i == 0 ? v.x : i == 1 ? v.y : v.z) = value; }

float screenLength(CanvasPoint a, CanvasPoint b) { return std::hypot(b.x - a.x, b.y - a.y); }
float segmentDistance(CanvasPoint p, CanvasPoint a, CanvasPoint b)
{
    const float abx = b.x - a.x, aby = b.y - a.y;
    const float t = std::clamp(((p.x - a.x) * abx + (p.y - a.y) * aby) / std::max(abx * abx + aby * aby, 1e-6f), 0.0f, 1.0f);
    return std::hypot(p.x - (a.x + abx * t), p.y - (a.y + aby * t));
}
// Inside a convex quad (either winding).
bool insideQuad(CanvasPoint p, const std::vector<CanvasPoint> &q)
{
    int sign = 0;
    for (size_t i = 0; i < q.size(); i++)
    {
        const CanvasPoint a = q[i], b = q[(i + 1) % q.size()];
        const float c = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
        const int s = c > 0 ? 1 : c < 0 ? -1 : 0;
        if (s != 0 && sign != 0 && s != sign)
            return false;
        if (s != 0)
            sign = s;
    }
    return true;
}

float snapped(float value, float step, bool on) { return on && step > 0 ? std::round(value / step) * step : value; }

// The distance along the line `origin` + t * `axis` (unit) of its point nearest the ray; false if
// they are (nearly) parallel.
bool nearestAlong(Vec3f from, Vec3f direction, Vec3f origin, Vec3f axis, float &t)
{
    const Vec3f w = from - origin;
    const float b = dot(direction, axis), d = dot(direction, w), e = dot(axis, w);
    const float denominator = 1 - b * b;
    if (denominator < 1e-5f)
        return false;
    t = (e - b * d) / denominator;
    return true;
}

// Where the ray meets the plane through `origin` with the unit `normal`; false if it doesn't (in front).
bool meetPlane(Vec3f from, Vec3f direction, Vec3f origin, Vec3f normal, Vec3f &at)
{
    const float facing = dot(direction, normal);
    if (std::fabs(facing) < 1e-5f)
        return false;
    const float t = dot(origin - from, normal) / facing;
    if (t < 0)
        return false;
    at = from + direction * t;
    return true;
}

float wrapRadians(float a)
{
    while (a > PI)
        a -= 2 * PI;
    while (a <= -PI)
        a += 2 * PI;
    return a;
}

float normaliseDegrees(float d)
{
    d = std::fmod(d, 360.0f);
    if (d > 180.0f)
        d -= 360.0f;
    if (d <= -180.0f)
        d += 360.0f;
    return d;
}

double round3(double v) { return std::round(v * 1000.0) / 1000.0; }
double roundScale(double v) { return round3(std::round(v * 4096.0) / 4096.0); } // fx12, then 3 decimals

OrderedJson number(double v)
{
    if (v == 0)
        v = 0; // no -0
    if (std::fabs(v) < 1e9 && v == std::floor(v))
        return OrderedJson(int64_t(v));
    return OrderedJson(v);
}

OrderedJson triple(Vec3f v, double steps)
{
    auto n = [&](float f) { return number(std::round(double(f) * steps) / steps); };
    return OrderedJson::array({n(v.x), n(v.y), n(v.z)});
}

bool sameVector(Vec3f a, Vec3f b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

int handleAxis(Gizmo3DHandle h)
{
    switch (h)
    {
    case Gizmo3DHandle::MoveX:
    case Gizmo3DHandle::MoveYZ:
    case Gizmo3DHandle::RotateX:
    case Gizmo3DHandle::ScaleX: return 0;
    case Gizmo3DHandle::MoveY:
    case Gizmo3DHandle::MoveXZ:
    case Gizmo3DHandle::RotateY:
    case Gizmo3DHandle::ScaleY: return 1;
    case Gizmo3DHandle::MoveZ:
    case Gizmo3DHandle::MoveXY:
    case Gizmo3DHandle::RotateZ:
    case Gizmo3DHandle::ScaleZ: return 2;
    default: return 3;
    }
}

} // namespace

// --- Matrix3f ---

Vec3f Matrix3f::operator*(Vec3f v) const
{
    return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
            m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
}

Matrix3f Matrix3f::operator*(const Matrix3f &o) const
{
    Matrix3f r;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            r.m[i][j] = m[i][0] * o.m[0][j] + m[i][1] * o.m[1][j] + m[i][2] * o.m[2][j];
    return r;
}

Matrix3f Matrix3f::inverse() const
{
    // The adjugate over the determinant, in doubles (a parent scaled small is still invertible).
    const double a = m[0][0], b = m[0][1], c = m[0][2], d = m[1][0], e = m[1][1], f = m[1][2], g = m[2][0],
                 h = m[2][1], i = m[2][2];
    const double A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g;
    const double det = a * A + b * B + c * C;
    if (std::fabs(det) < 1e-12)
        return Matrix3f{};
    const double k = 1.0 / det;
    Matrix3f r;
    r.m[0][0] = float(A * k);
    r.m[1][0] = float(B * k);
    r.m[2][0] = float(C * k);
    r.m[0][1] = float(-(b * i - c * h) * k);
    r.m[1][1] = float((a * i - c * g) * k);
    r.m[2][1] = float(-(a * h - b * g) * k);
    r.m[0][2] = float((b * f - c * e) * k);
    r.m[1][2] = float(-(a * f - c * d) * k);
    r.m[2][2] = float((a * e - b * d) * k);
    return r;
}

Matrix3f Matrix3f::fromColumns(Vec3f x, Vec3f y, Vec3f z)
{
    Matrix3f r;
    const Vec3f c[3] = {x, y, z};
    for (int j = 0; j < 3; j++)
    {
        r.m[0][j] = c[j].x;
        r.m[1][j] = c[j].y;
        r.m[2][j] = c[j].z;
    }
    return r;
}

Matrix3f Matrix3f::fromEulerDegrees(Vec3f degrees)
{
    const float cx = std::cos(degrees.x * RADIANS), sx = std::sin(degrees.x * RADIANS);
    const float cy = std::cos(degrees.y * RADIANS), sy = std::sin(degrees.y * RADIANS);
    const float cz = std::cos(degrees.z * RADIANS), sz = std::sin(degrees.z * RADIANS);
    Matrix3f rx, ry, rz;
    rx.m[1][1] = cx, rx.m[1][2] = -sx, rx.m[2][1] = sx, rx.m[2][2] = cx;
    ry.m[0][0] = cy, ry.m[0][2] = sy, ry.m[2][0] = -sy, ry.m[2][2] = cy;
    rz.m[0][0] = cz, rz.m[0][1] = -sz, rz.m[1][0] = sz, rz.m[1][1] = cz;
    return ry * rx * rz;
}

Matrix3f Matrix3f::fromAxisAngle(Vec3f axis, float degrees)
{
    // Rodrigues: c I + s [axis]x + (1 - c) axis axis^T.
    const float c = std::cos(degrees * RADIANS), s = std::sin(degrees * RADIANS), t = 1 - c;
    const float x = axis.x, y = axis.y, z = axis.z;
    Matrix3f r;
    r.m[0][0] = c + t * x * x, r.m[0][1] = t * x * y - s * z, r.m[0][2] = t * x * z + s * y;
    r.m[1][0] = t * x * y + s * z, r.m[1][1] = c + t * y * y, r.m[1][2] = t * y * z - s * x;
    r.m[2][0] = t * x * z - s * y, r.m[2][1] = t * y * z + s * x, r.m[2][2] = c + t * z * z;
    return r;
}

Vec3f Matrix3f::eulerDegrees() const
{
    // Ry Rx Rz has m12 = -sin x, m02 / m22 = tan y, m10 / m11 = tan z.
    const float m12 = std::clamp(m[1][2], -1.0f, 1.0f);
    Vec3f e;
    if (std::fabs(m12) < 0.99999f)
    {
        e.x = std::asin(-m12);
        e.y = std::atan2(m[0][2], m[2][2]);
        e.z = std::atan2(m[1][0], m[1][1]);
    }
    else
    {
        // Straight up or down: y and z turn about the same line; z is taken as 0.
        e.x = m12 < 0 ? PI / 2 : -PI / 2;
        e.y = std::atan2(-m[2][0], m[0][0]);
        e.z = 0;
    }
    return {normaliseDegrees(e.x / RADIANS), normaliseDegrees(e.y / RADIANS), normaliseDegrees(e.z / RADIANS)};
}

Affine3f Affine3f::of(const Transform3DValues &v)
{
    Matrix3f scale;
    scale.m[0][0] = v.scale.x, scale.m[1][1] = v.scale.y, scale.m[2][2] = v.scale.z;
    return {Matrix3f::fromEulerDegrees(v.rotation) * scale, v.position};
}

// --- TransformGizmo3D ---

void TransformGizmo3D::place(const Affine3f &parent, const Transform3DValues &local)
{
    parent_ = parent;
    local_ = local;
    origin_ = parent.apply(local.position);
}

void TransformGizmo3D::axes(bool localAxes, Vec3f out[3]) const
{
    static const Vec3f WORLD[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const Matrix3f global = parent_.linear * Affine3f::of(local_).linear;
    for (int i = 0; i < 3; i++)
        out[i] = localAxes ? unit(global.column(i), WORLD[i]) : WORLD[i];
}

std::vector<GizmoShape> TransformGizmo3D::shapes(Gizmo3DTool tool, bool localAxes, const OrbitCamera &camera,
                                                 float width, float height, float armPixels) const
{
    std::vector<GizmoShape> out;
    CanvasPoint centre;
    if (!camera.project(origin_, width, height, centre.x, centre.y))
        return out;
    const float arm = armPixels * camera.metresPerPixel(origin_, height); // metres
    Vec3f axis[3];
    axes(tool == Gizmo3DTool::Scale || localAxes, axis);
    auto project = [&](Vec3f p, CanvasPoint &s) { return camera.project(p, width, height, s.x, s.y); };
    // The line of sight at the gizmo (towards it).
    const Vec3f sight = camera.orthogonal ? camera.axes().back * -1.0f : unit(origin_ - camera.eye(), {0, 0, -1});

    if (tool == Gizmo3DTool::Move || tool == Gizmo3DTool::Scale)
        for (int i = 0; i < 3; i++)
        {
            GizmoShape s;
            s.axis = i;
            const bool move = tool == Gizmo3DTool::Move;
            s.handle = move ? Gizmo3DHandle(int(Gizmo3DHandle::MoveX) + i) : Gizmo3DHandle(int(Gizmo3DHandle::ScaleX) + i);
            s.form = move ? GizmoShape::Form::Arrow : GizmoShape::Form::ScaleArm;
            CanvasPoint base, tip;
            if (!project(origin_ + axis[i] * (move ? arm * 0.15f : 0.0f), base) ||
                !project(origin_ + axis[i] * (move ? arm : arm * 0.85f), tip))
                continue;
            if (screenLength(centre, tip) < armPixels * 0.2f)
                continue; // seen end on
            s.points = {base, tip};
            out.push_back(std::move(s));
        }
    if (tool == Gizmo3DTool::Move)
        for (int k = 0; k < 3; k++)
        {
            if (std::fabs(dot(axis[k], sight)) < 0.2f)
                continue; // the plane is seen edge on
            const Vec3f a = axis[(k + 1) % 3], b = axis[(k + 2) % 3];
            const float s0 = arm * 0.25f, s1 = arm * 0.45f;
            GizmoShape s;
            s.axis = k;
            s.handle = Gizmo3DHandle(int(Gizmo3DHandle::MoveYZ) + k);
            s.form = GizmoShape::Form::Square;
            bool seen = true;
            for (const auto &[u, v] : {std::pair<float, float>{s0, s0}, {s1, s0}, {s1, s1}, {s0, s1}})
            {
                CanvasPoint p;
                seen = seen && project(origin_ + a * u + b * v, p);
                s.points.push_back(p);
            }
            if (seen)
                out.push_back(std::move(s));
        }
    if (tool == Gizmo3DTool::Rotate)
    {
        const float depth = camera.depthOf(origin_);
        constexpr int POINTS = 64;
        for (int i = 0; i < 3; i++)
        {
            const Vec3f u = axis[(i + 1) % 3], v = axis[(i + 2) % 3];
            GizmoShape s;
            s.axis = i;
            s.handle = Gizmo3DHandle(int(Gizmo3DHandle::RotateX) + i);
            s.form = GizmoShape::Form::Ring;
            bool seen = true;
            for (int k = 0; k < POINTS && seen; k++)
            {
                const float a = 2 * PI * float(k) / POINTS;
                const Vec3f p = origin_ + (u * std::cos(a) + v * std::sin(a)) * (arm * 0.85f);
                CanvasPoint sp;
                seen = project(p, sp);
                s.points.push_back(sp);
                s.nearSide.push_back(camera.depthOf(p) <= depth + 1e-6f);
            }
            if (seen)
                out.push_back(std::move(s));
        }
        GizmoShape view;
        view.handle = Gizmo3DHandle::RotateView;
        view.form = GizmoShape::Form::Ring;
        for (int k = 0; k < POINTS; k++)
        {
            const float a = 2 * PI * float(k) / POINTS;
            view.points.push_back({centre.x + std::cos(a) * armPixels * 1.05f, centre.y + std::sin(a) * armPixels * 1.05f});
            view.nearSide.push_back(true);
        }
        out.push_back(std::move(view));
    }
    if (tool == Gizmo3DTool::Scale)
    {
        GizmoShape s;
        s.handle = Gizmo3DHandle::ScaleAll;
        s.form = GizmoShape::Form::Centre;
        s.points = {centre};
        out.push_back(std::move(s));
    }
    return out;
}

Gizmo3DHandle TransformGizmo3D::pick(const std::vector<GizmoShape> &shapes, CanvasPoint mouse)
{
    constexpr float REACH = 7.0f;
    Gizmo3DHandle best = Gizmo3DHandle::None;
    float bestScore = FLT_MAX;
    auto offer = [&](Gizmo3DHandle h, float score) {
        if (score < bestScore)
        {
            bestScore = score;
            best = h;
        }
    };
    for (const GizmoShape &s : shapes)
        switch (s.form)
        {
        case GizmoShape::Form::Arrow:
        case GizmoShape::Form::ScaleArm:
        {
            const float tip = screenLength(mouse, s.points[1]);
            if (tip <= REACH + 3)
                offer(s.handle, tip - 3); // the head is bigger than the line
            else if (const float d = segmentDistance(mouse, s.points[0], s.points[1]); d <= REACH)
                offer(s.handle, d);
            break;
        }
        case GizmoShape::Form::Square:
            if (insideQuad(mouse, s.points))
                offer(s.handle, 1); // behind an arrow's line or head, ahead of the rest
            break;
        case GizmoShape::Form::Ring:
            for (size_t k = 0; k < s.points.size(); k++)
            {
                const size_t n = (k + 1) % s.points.size();
                const float d = segmentDistance(mouse, s.points[k], s.points[n]);
                // The far half is drawn faintly and loses to anything on the near half.
                const float score = s.nearSide[k] || s.nearSide[n] ? d : d + 4;
                if (d <= REACH)
                    offer(s.handle, score + (s.handle == Gizmo3DHandle::RotateView ? 1 : 0));
            }
            break;
        case GizmoShape::Form::Centre:
            if (const float d = screenLength(mouse, s.points[0]); d <= REACH + 3)
                offer(s.handle, d - 5); // ahead of the arms' bases
            break;
        }
    return best;
}

void TransformGizmo3D::begin(Gizmo3DHandle handle, bool localAxes, const OrbitCamera &camera, float width,
                             float height, CanvasPoint mouse)
{
    handle_ = handle;
    start_ = local_;
    localAxes_ = localAxes;
    degrees_ = 0;
    const bool scale = handle >= Gizmo3DHandle::ScaleX;
    axes(scale || localAxes, dragAxes_);
    Vec3f from, direction;
    camera.ray(mouse.x, mouse.y, width, height, from, direction);
    camera.project(origin_, width, height, centre_.x, centre_.y);
    const int i = handleAxis(handle);
    switch (handle)
    {
    case Gizmo3DHandle::MoveX:
    case Gizmo3DHandle::MoveY:
    case Gizmo3DHandle::MoveZ:
    case Gizmo3DHandle::ScaleX:
    case Gizmo3DHandle::ScaleY:
    case Gizmo3DHandle::ScaleZ:
        if (!nearestAlong(from, direction, origin_, dragAxes_[i], startAlong_))
            startAlong_ = 0;
        break;
    case Gizmo3DHandle::MoveYZ:
    case Gizmo3DHandle::MoveXZ:
    case Gizmo3DHandle::MoveXY:
        startHit_ = meetPlane(from, direction, origin_, dragAxes_[i], startOnPlane_);
        break;
    case Gizmo3DHandle::RotateX:
    case Gizmo3DHandle::RotateY:
    case Gizmo3DHandle::RotateZ:
    case Gizmo3DHandle::RotateView:
        rotateAxis_ = handle == Gizmo3DHandle::RotateView ? camera.axes().back : dragAxes_[i];
        lastAngle_ = std::atan2(-(mouse.y - centre_.y), mouse.x - centre_.x);
        turned_ = 0;
        break;
    case Gizmo3DHandle::ScaleAll:
        startDistance_ = std::max(screenLength(mouse, centre_), 4.0f);
        break;
    case Gizmo3DHandle::None: break;
    }
}

Transform3DValues TransformGizmo3D::drag(const OrbitCamera &camera, float width, float height, CanvasPoint mouse,
                                         const Snap3D &snap)
{
    Transform3DValues v = start_;
    Vec3f from, direction;
    camera.ray(mouse.x, mouse.y, width, height, from, direction);
    const int i = handleAxis(handle_);
    const Matrix3f toParent = parent_.linear.inverse();
    switch (handle_)
    {
    case Gizmo3DHandle::MoveX:
    case Gizmo3DHandle::MoveY:
    case Gizmo3DHandle::MoveZ:
    {
        float along;
        if (nearestAlong(from, direction, origin_, dragAxes_[i], along))
            v.position = start_.position + toParent * (dragAxes_[i] * snapped(along - startAlong_, snap.metres, snap.on));
        break;
    }
    case Gizmo3DHandle::MoveYZ:
    case Gizmo3DHandle::MoveXZ:
    case Gizmo3DHandle::MoveXY:
    {
        Vec3f at;
        if (!startHit_ || !meetPlane(from, direction, origin_, dragAxes_[i], at))
            break;
        const Vec3f a = dragAxes_[(i + 1) % 3], b = dragAxes_[(i + 2) % 3], moved = at - startOnPlane_;
        const Vec3f world = a * snapped(dot(moved, a), snap.metres, snap.on) + b * snapped(dot(moved, b), snap.metres, snap.on);
        v.position = start_.position + toParent * world;
        break;
    }
    case Gizmo3DHandle::RotateX:
    case Gizmo3DHandle::RotateY:
    case Gizmo3DHandle::RotateZ:
    case Gizmo3DHandle::RotateView:
    {
        const float angle = std::atan2(-(mouse.y - centre_.y), mouse.x - centre_.x);
        turned_ += wrapRadians(angle - lastAngle_);
        lastAngle_ = angle;
        // Counter-clockwise on the screen turns counter-clockwise about an axis facing the viewer.
        const Vec3f toViewer = camera.orthogonal ? camera.axes().back : camera.eye() - origin_;
        const float sign = dot(rotateAxis_, toViewer) >= 0 ? 1.0f : -1.0f;
        const float degrees = degrees_ = snapped(turned_ * sign / RADIANS, snap.degrees, snap.on);
        // The world's axis seen from the parent; the turn goes before the node's own rotation.
        const Vec3f axis = unit(toParent * rotateAxis_, rotateAxis_);
        v.rotation = (Matrix3f::fromAxisAngle(axis, degrees) * Matrix3f::fromEulerDegrees(start_.rotation)).eulerDegrees();
        if (degrees == 0)
            v.rotation = start_.rotation;
        break;
    }
    case Gizmo3DHandle::ScaleX:
    case Gizmo3DHandle::ScaleY:
    case Gizmo3DHandle::ScaleZ:
    {
        float along;
        if (std::fabs(startAlong_) < 1e-6f || !nearestAlong(from, direction, origin_, dragAxes_[i], along))
            break;
        const float factor = std::max(1 + snapped(along / startAlong_ - 1, snap.scalePercent / 100, snap.on), 0.01f);
        setComponent(v.scale, i, component(start_.scale, i) * factor);
        break;
    }
    case Gizmo3DHandle::ScaleAll:
    {
        const float ratio = screenLength(mouse, centre_) / startDistance_;
        const float factor = std::max(1 + snapped(ratio - 1, snap.scalePercent / 100, snap.on), 0.01f);
        v.scale = start_.scale * factor;
        break;
    }
    case Gizmo3DHandle::None: break;
    }
    return rounded(v);
}

Transform3DValues TransformGizmo3D::follow(const Affine3f &parent, const Transform3DValues &start,
                                           const Transform3DValues &now) const
{
    Transform3DValues v = start;
    const Matrix3f toParent = parent.linear.inverse();
    if (handle_ >= Gizmo3DHandle::ScaleX)
    {
        auto ratio = [](float a, float b) { return a == 0 ? 1.0f : b / a; };
        v.scale = {start.scale.x * ratio(start_.scale.x, now.scale.x), start.scale.y * ratio(start_.scale.y, now.scale.y),
                   start.scale.z * ratio(start_.scale.z, now.scale.z)};
    }
    else if (handle_ >= Gizmo3DHandle::RotateX)
    {
        if (degrees_ == 0)
            return start;
        Vec3f axis = rotateAxis_;
        if (localAxes_ && handle_ != Gizmo3DHandle::RotateView)
            axis = unit((parent.linear * Affine3f::of(start).linear).column(handleAxis(handle_)), rotateAxis_);
        axis = unit(toParent * axis, axis);
        v.rotation = (Matrix3f::fromAxisAngle(axis, degrees_) * Matrix3f::fromEulerDegrees(start.rotation)).eulerDegrees();
    }
    else
        v.position = start.position + toParent * (parent_.linear * (now.position - start_.position));
    return rounded(v);
}

Vec3f groundStep(const OrbitCamera &camera, int right, int forward)
{
    // The camera never rolls, so its right lies on the ground; forward is a quarter turn from it, which
    // also holds looking straight down.
    const Vec3f r = camera.axes().right;
    const Vec3f along = std::fabs(r.x) >= std::fabs(r.z) ? Vec3f{r.x < 0 ? -1.0f : 1.0f, 0, 0}
                                                         : Vec3f{0, 0, r.z < 0 ? -1.0f : 1.0f};
    const Vec3f ahead{along.z, 0, -along.x};
    return along * float(right) + ahead * float(forward);
}

Transform3DValues TransformGizmo3D::rounded(const Transform3DValues &v)
{
    Transform3DValues r;
    r.position = {float(round3(v.position.x)), float(round3(v.position.y)), float(round3(v.position.z))};
    auto angle = [](float d) { return float(std::round(double(normaliseDegrees(d)) * 100) / 100); };
    r.rotation = {angle(v.rotation.x), angle(v.rotation.y), angle(v.rotation.z)};
    r.scale = {float(roundScale(v.scale.x)), float(roundScale(v.scale.y)), float(roundScale(v.scale.z))};
    return r;
}

// Rounded in floats (as the live node gets them), then again in doubles: 12.35f is 12.3500004 as a double.
OrderedJson TransformGizmo3D::positionValue(Vec3f p) { return triple(rounded({p, {}, {1, 1, 1}}).position, 1000); }
OrderedJson TransformGizmo3D::rotationValue(Vec3f d) { return triple(rounded({{}, d, {1, 1, 1}}).rotation, 100); }
OrderedJson TransformGizmo3D::scaleValue(Vec3f s) { return triple(rounded({{}, {}, s}).scale, 1000); }

OrderedJson TransformGizmo3D::changes(const Transform3DValues &now, const std::string &nodeName,
                                      std::string &label) const
{
    OrderedJson values = OrderedJson::object();
    const Transform3DValues a = rounded(start_), b = rounded(now);
    if (!sameVector(a.position, b.position))
    {
        values["position"] = positionValue(b.position);
        label = "Move " + nodeName;
    }
    if (!sameVector(a.rotation, b.rotation))
    {
        values["rotation"] = rotationValue(b.rotation);
        label = "Rotate " + nodeName;
    }
    if (!sameVector(a.scale, b.scale))
    {
        values["scale"] = scaleValue(b.scale);
        label = "Scale " + nodeName;
    }
    return values;
}
