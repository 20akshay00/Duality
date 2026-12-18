#include "editor/canvas/view_3d/path_tool_3d.h"

#include "duality/nodes/3d/paths/path3d.h"
#include "editor/canvas/view_2d/gizmos/gizmo.h"          // gizmo_style: the 2D canvas's handles
#include "editor/canvas/view_2d/gizmos/shape_geometry.h" // shapeNumber

#include "imgui.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr uint32_t PATH_RGB = 0x60a0ff; // gizmo_style::PATH, the 2D canvas's path blue

float toFloat(fx12 v) { return float(v.raw()) / 4096.0f; }
fx12 toFx(float v) { return fx12::fromRaw(int32_t(std::lround(v * 4096.0f))); }
Vec3f toVec(Vector3 v) { return {toFloat(v.x), toFloat(v.y), toFloat(v.z)}; }
Vector3 toVector(Vec3f v) { return {toFx(v.x), toFx(v.y), toFx(v.z)}; }
bool isZero(Vec3f v) { return v.x == 0 && v.y == 0 && v.z == 0; }
bool same(Vec3f a, Vec3f b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
// A centimetre: what a drag writes (the scene file's numbers stay short).
float toCentimetre(float v) { return std::round(v * 100.0f) / 100.0f; }
Vec3f rounded(Vec3f v) { return {toCentimetre(v.x), toCentimetre(v.y), toCentimetre(v.z)}; }

std::vector<Vec3f> pointsOf(Point3List list)
{
    std::vector<Vec3f> out;
    for (int i = 0; i < list.count; i++)
        out.push_back(toVec(list.points[i]));
    return out;
}

Vec3f worldOf(const Path3D &path, Vec3f local) { return toVec(path.globalTransform() * toVector(local)); }
Vec3f localOf(const Path3D &path, Vec3f world) { return toVec(path.globalTransform().affineInverse() * toVector(world)); }

void apply(Path3D &path, const std::vector<Vec3f> &points, const std::vector<Vec3f> &ins, const std::vector<Vec3f> &outs)
{
    Vector3 p[Path3D::MAX_POINTS], in[Path3D::MAX_POINTS], out[Path3D::MAX_POINTS];
    const int n = std::min(int(points.size()), Path3D::MAX_POINTS);
    for (int i = 0; i < n; i++)
    {
        p[i] = toVector(points[i]);
        in[i] = i < int(ins.size()) ? toVector(ins[i]) : Vector3{};
        out[i] = i < int(outs.size()) ? toVector(outs[i]) : Vector3{};
    }
    path.setPoints({p, n});
    path.setInHandles({in, n});
    path.setOutHandles({out, n});
}

OrderedJson listJson(const std::vector<Vec3f> &list)
{
    OrderedJson out = OrderedJson::array();
    for (const Vec3f &v : list)
        out.push_back(OrderedJson::array({shapeNumber(v.x), shapeNumber(v.y), shapeNumber(v.z)}));
    return out;
}

OrderedJson values(const std::vector<Vec3f> &points, const std::vector<Vec3f> &ins, const std::vector<Vec3f> &outs)
{
    OrderedJson v = OrderedJson::object();
    v["points"] = listJson(points);
    v["inHandles"] = listJson(ins);
    v["outHandles"] = listJson(outs);
    return v;
}

void addPathLines(const Node &node, const Node *selected, const OrbitCamera &camera, float width, float height,
                  std::vector<ViewLine> &out)
{
    const Node3D *n3 = node.as<Node3D>();
    if (n3 && !n3->isVisibleInTree())
        return;
    if (const Path3D *path = node.as<Path3D>())
    {
        const Path3D::Curve &curve = path->curve();
        const bool bright = &node == selected;
        for (int i = 0; i + 1 < curve.count(); i++)
        {
            ViewLine l;
            const Vec3f a = worldOf(*path, toVec(curve.at(i))), b = worldOf(*path, toVec(curve.at(i + 1)));
            if (!camera.projectLine(a, b, width, height, l.x0, l.y0, l.x1, l.y1, &l.depth0, &l.depth1))
                continue;
            l.rgb = PATH_RGB;
            l.alpha0 = l.alpha1 = bright ? 1.0f : 0.45f;
            l.behindAlpha = 0.3f;
            out.push_back(l);
        }
    }
    for (const Node &child : node.children())
        addPathLines(child, selected, camera, width, height, out);
}

} // namespace

void PathTool3D::addLines(const Node &root, const Node *selected, const OrbitCamera &camera, float width,
                          float height, std::vector<ViewLine> &out)
{
    addPathLines(root, selected, camera, width, height, out);
}

bool PathTool3D::handleMouse(Path3D &path, const OrbitCamera &camera, CanvasPoint origin, CanvasPoint size,
                             bool hovered, bool editable, const std::function<Vec3f(CanvasPoint)> &dropAt,
                             OrderedJson &changes, std::string &label)
{
    if (active_ && active_ != &path)
        active_ = nullptr; // the selection changed under a drag
    const std::vector<Vec3f> points = pointsOf(path.points()), ins = pointsOf(path.inHandles()),
                             outs = pointsOf(path.outHandles());
    const int n = int(points.size());
    const ImVec2 m = ImGui::GetIO().MousePos;
    const CanvasPoint mouse{m.x, m.y};
    const bool shift = ImGui::GetIO().KeyShift;

    // Each handle's place on the canvas; `visible` false where it is behind the eye.
    std::vector<CanvasPoint> screen(size_t(3 * n));
    std::vector<bool> visible(size_t(3 * n), false);
    for (int i = 0; i < n; i++)
        for (int k = 0; k < 3; k++)
        {
            const Vec3f offset = k == 0 ? Vec3f{} : k == 1 ? ins[size_t(i)] : outs[size_t(i)];
            if (k > 0 && isZero(offset))
                continue;
            float x, y;
            if (camera.project(worldOf(path, points[size_t(i)] + offset), size.x, size.y, x, y))
            {
                screen[size_t(3 * i + k)] = {origin.x + x, origin.y + y};
                visible[size_t(3 * i + k)] = true;
            }
        }

    // The handle under the mouse: pulled-out handles first (they sit apart from their point); with
    // Shift a point gives its out handle, to pull both out.
    int under = -1;
    if (hovered && !active_)
    {
        if (!shift)
            for (int h = 0; h < 3 * n && under < 0; h++)
                if (h % 3 != 0 && visible[size_t(h)] && gizmo_style::onHandle(screen[size_t(h)], mouse))
                    under = h;
        for (int i = 0; i < n && under < 0; i++)
            if (visible[size_t(3 * i)] && gizmo_style::onHandle(screen[size_t(3 * i)], mouse))
                under = shift ? 3 * i + 2 : 3 * i;
    }

    ImDrawList *draw = ImGui::GetWindowDrawList();
    for (int i = 0; i < n; i++)
    {
        for (int k = 1; k < 3; k++)
            if (visible[size_t(3 * i + k)] && visible[size_t(3 * i)])
            {
                const CanvasPoint a = screen[size_t(3 * i)], b = screen[size_t(3 * i + k)];
                draw->AddLine({a.x, a.y}, {b.x, b.y}, gizmo_style::faint(gizmo_style::HANDLE), 1.0f);
                gizmo_style::drawHandle(draw, b, under == 3 * i + k || handle_ == 3 * i + k, true);
            }
        if (visible[size_t(3 * i)])
            gizmo_style::drawHandle(draw, screen[size_t(3 * i)], under == 3 * i || (active_ && handle_ == 3 * i));
    }
    if (!editable)
        return false;

    if (active_) // dragging
    {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            Vec3f from, direction;
            camera.ray(mouse.x - origin.x, mouse.y - origin.y, size.x, size.y, from, direction);
            const float along = dot(direction, planeNormal_);
            if (std::fabs(along) > 1e-5f)
            {
                const Vec3f world = from + direction * (dot(planePoint_ - from, planeNormal_) / along);
                const Vec3f local = rounded(localOf(path, world));
                Snapshot now = start_;
                const size_t i = size_t(handle_ / 3);
                if (handle_ % 3 == 0)
                    now.points[i] = local;
                else
                {
                    const Vec3f offset = local - now.points[i];
                    (handle_ % 3 == 1 ? now.ins : now.outs)[i] = offset;
                    if (mirror_)
                        (handle_ % 3 == 1 ? now.outs : now.ins)[i] = offset * -1.0f;
                }
                apply(path, now.points, now.ins, now.outs);
            }
            return true;
        }
        // Released: one undoable step, if anything moved.
        active_ = nullptr;
        bool moved = false;
        for (int i = 0; i < n; i++)
            moved = moved || !same(points[size_t(i)], start_.points[size_t(i)]) ||
                    !same(ins[size_t(i)], start_.ins[size_t(i)]) || !same(outs[size_t(i)], start_.outs[size_t(i)]);
        if (moved)
        {
            changes = values(points, ins, outs);
            label = handle_ % 3 == 0 ? "Move path point" : "Move path handle";
        }
        handle_ = -1;
        return true;
    }

    if (!hovered)
        return false;
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::GetIO().KeyCtrl)
    {
        if (n >= Path3D::MAX_POINTS)
            return true; // full: the inspector shows the count
        std::vector<Vec3f> p = points, in = ins, out = outs;
        p.push_back(rounded(localOf(path, dropAt(mouse))));
        in.push_back({});
        out.push_back({});
        changes = values(p, in, out);
        label = "Add path point";
        return true;
    }
    if (under < 0)
        return false;
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        active_ = &path;
        handle_ = under;
        mirror_ = shift;
        start_ = {points, ins, outs};
        const size_t i = size_t(under / 3);
        const Vec3f offset = under % 3 == 0 ? Vec3f{} : under % 3 == 1 ? ins[i] : outs[i];
        planePoint_ = worldOf(path, points[i] + offset);
        planeNormal_ = camera.axes().back;
        return true;
    }
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Right))
    {
        std::vector<Vec3f> p = points, in = ins, out = outs;
        const size_t i = size_t(under / 3);
        if (under % 3 == 0 && !shift)
        {
            p.erase(p.begin() + long(i));
            in.erase(in.begin() + long(i));
            out.erase(out.begin() + long(i));
            label = "Remove path point";
        }
        else
        {
            (under % 3 == 1 ? in : out)[i] = {};
            label = "Remove path handle";
        }
        changes = values(p, in, out);
        return true;
    }
    return true; // over a handle: the view doesn't pick through it
}
