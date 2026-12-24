#include "editor/canvas/view_3d/viewport_3d.h"


#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/directional_light3d.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/3d/paths/path3d.h"
#include "duality/pc_tools/monitor/monitor_style.h"
#include "duality/render/3d/mesh.h"
#include "editor/canvas/preview/canvas_textures.h"
#include "editor/canvas/preview/preview_platform.h"
#include "editor/canvas/preview/preview_scene.h"
#include "editor/canvas/preview/screens_picture.h"
#include "editor/canvas/view_3d/collision_shape_lines.h"
#include "editor/canvas/view_3d/view_grid.h"
#include "editor/widgets/editor_metrics.h"

#include "imgui.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <vector>

namespace {

using monitor_style::rgb;

const ImU32 AXIS_X = rgb(0xe5484d), AXIS_Y = rgb(0x6cc24a), AXIS_Z = rgb(0x4c8df6);
const ImU32 THREE_D = rgb(0xff8f5c); // the 3D node family's colour (editor/icons/README.md)
constexpr uint32_t OUTLINE_ARGB = 0xFFFF8F5Cu;
constexpr float MARKER_RADIUS = 6.0f;

float toFloat(fx12 v) { return float(v.raw()) / 4096.0f; }
Vec3f toVec(Vector3 v) { return {toFloat(v.x), toFloat(v.y), toFloat(v.z)}; }
Vec3f apply(const Transform3D &t, Vec3f p)
{
    return toVec(t.basis.x) * p.x + toVec(t.basis.y) * p.y + toVec(t.basis.z) * p.z + toVec(t.origin);
}
ImU32 withAlpha(ImU32 colour, int alpha) { return (colour & 0x00FFFFFFu) | (ImU32(alpha) << 24); }

// The meshes drawn for `node` and everything under it.
void meshesUnder(const Node &node, std::vector<const Node *> &out)
{
    if (const MeshInstance3D *m = node.as<MeshInstance3D>(); m && m->mesh)
        out.push_back(m);
    for (const Node &child : node.children())
        meshesUnder(child, out);
}

// Points that bound `node` and what is under it: its meshes' box corners, other 3D nodes' origins.
void boundsUnder(const Node &node, Vec3f &mn, Vec3f &mx, bool &any)
{
    auto add = [&](Vec3f p) {
        mn = any ? Vec3f{std::min(mn.x, p.x), std::min(mn.y, p.y), std::min(mn.z, p.z)} : p;
        mx = any ? Vec3f{std::max(mx.x, p.x), std::max(mx.y, p.y), std::max(mx.z, p.z)} : p;
        any = true;
    };
    if (const Node3D *n3 = node.as<Node3D>())
    {
        const MeshInstance3D *m = node.as<MeshInstance3D>();
        if (m && m->mesh)
        {
            const Vec3f a = toVec(m->mesh->bounds.position), b = toVec(m->mesh->bounds.end());
            for (int k = 0; k < 8; k++)
                add(apply(n3->globalTransform(), {k & 1 ? b.x : a.x, k & 2 ? b.y : a.y, k & 4 ? b.z : a.z}));
        }
        else
            add(toVec(n3->globalPosition()));
    }
    for (const Node &child : node.children())
        boundsUnder(child, mn, mx, any);
}

ImVec2 at(CanvasPoint origin, float x, float y) { return {origin.x + x, origin.y + y}; }

} // namespace

void Viewport3D::navigate(OrbitCamera &camera, CanvasPoint size)
{
    const ImGuiIO &io = ImGui::GetIO();
    const bool hovered = ImGui::IsItemHovered(), active = ImGui::IsItemActive();
    if (hovered && io.MouseWheel != 0)
        camera.zoom(io.MouseWheel);
    // Pan: Shift + middle drag (Godot), or Space + left or middle drag (the 2D World view's way).
    const bool space = ImGui::IsKeyDown(ImGuiKey_Space);
    if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0))
    {
        if (io.KeyShift || space)
            camera.pan(io.MouseDelta.x, io.MouseDelta.y, size.y);
        else
            camera.orbit(io.MouseDelta.x, io.MouseDelta.y);
    }
    panningWithSpace_ = space && active && ImGui::IsMouseDown(ImGuiMouseButton_Left);
    if (panningWithSpace_ && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0))
        camera.pan(io.MouseDelta.x, io.MouseDelta.y, size.y);
    flying_ = active && ImGui::IsMouseDown(ImGuiMouseButton_Right);
    if (!flying_)
        return;
    camera.look(io.MouseDelta.x, io.MouseDelta.y);
    // Faster from further away, as the view is bigger; Shift: three times as fast.
    const float speed = std::max(camera.distance, 1.0f) * (io.KeyShift ? 3.0f : 1.0f) * io.DeltaTime;
    auto axis = [](ImGuiKey plus, ImGuiKey minus) {
        return (ImGui::IsKeyDown(plus) ? 1.0f : 0.0f) - (ImGui::IsKeyDown(minus) ? 1.0f : 0.0f);
    };
    camera.fly(axis(ImGuiKey_D, ImGuiKey_A) * speed, axis(ImGuiKey_E, ImGuiKey_Q) * speed,
               axis(ImGuiKey_W, ImGuiKey_S) * speed);
}

void Viewport3D::handleViewKeys(OrbitCamera &camera, const PreviewScene &preview)
{
    const bool ctrl = ImGui::GetIO().KeyCtrl;
    if (ImGui::IsKeyPressed(ImGuiKey_Home, false))
        resetView(camera, preview);
    if (ImGui::IsKeyPressed(ImGuiKey_Keypad1, false))
        camera.setView(ctrl ? OrbitView::Back : OrbitView::Front);
    if (ImGui::IsKeyPressed(ImGuiKey_Keypad3, false))
        camera.setView(ctrl ? OrbitView::Left : OrbitView::Right);
    if (ImGui::IsKeyPressed(ImGuiKey_Keypad7, false))
        camera.setView(ctrl ? OrbitView::Bottom : OrbitView::Top);
    if (ImGui::IsKeyPressed(ImGuiKey_Keypad5, false))
        camera.orthogonal = !camera.orthogonal;
}

void Viewport3D::frame(OrbitCamera &camera, const PreviewScene &preview, const Node *node)
{
    const Node *from = node ? node : preview.root();
    Vec3f mn, mx;
    bool any = false;
    if (from)
        boundsUnder(*from, mn, mx, any);
    if (!any)
    {
        camera.frame({0, 0, 0}, 2);
        return;
    }
    const Vec3f half = (mx - mn) * 0.5f;
    camera.frame(mn + half, std::sqrt(dot(half, half)));
}

void Viewport3D::resetView(OrbitCamera &camera, const PreviewScene &preview)
{
    camera.reset();
    frame(camera, preview, nullptr);
}

void Viewport3D::drawViewMenu(OrbitCamera &camera, bool &throughCamera, const PreviewScene &preview,
                              const Node *selected, CanvasPoint origin)
{
    ImGui::SetCursorScreenPos({origin.x + 8, origin.y + 8});
    const char *label = throughCamera ? "Camera3D" : camera.orthogonal ? "Orthogonal" : "Perspective";
    char button[48];
    std::snprintf(button, sizeof button, "%s##view3d", label);
    if (ImGui::Button(button))
        ImGui::OpenPopup("##view3dMenu");
    if (ImGui::BeginPopup("##view3dMenu"))
    {
        static const struct
        {
            const char *name, *key;
            OrbitView view;
        } VIEWS[] = {{"Front", "Num 1", OrbitView::Front},  {"Back", "Ctrl+Num 1", OrbitView::Back},
                     {"Right", "Num 3", OrbitView::Right},  {"Left", "Ctrl+Num 3", OrbitView::Left},
                     {"Top", "Num 7", OrbitView::Top},      {"Bottom", "Ctrl+Num 7", OrbitView::Bottom}};
        for (const auto &v : VIEWS)
            if (ImGui::MenuItem(v.name, v.key, false, !throughCamera))
                camera.setView(v.view);
        ImGui::Separator();
        if (ImGui::MenuItem("Orthogonal", "Num 5", camera.orthogonal, !throughCamera))
            camera.orthogonal = !camera.orthogonal;
        if (ImGui::MenuItem(selected ? "Frame selection" : "Frame scene", "F", false, !throughCamera))
            frame(camera, preview, selected);
        if (ImGui::MenuItem("Reset view", "Home", false, !throughCamera))
            resetView(camera, preview);
        ImGui::EndPopup();
    }
    ImGui::SameLine(0, editor_metrics::inGroup());
    if (throughCamera)
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    if (ImGui::Button("Camera##view3dCamera"))
        throughCamera = !throughCamera;
    if (throughCamera)
        ImGui::PopStyleColor();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Through the scene's Camera3D: the main screen as the DS shows it (click: select)");
}

// Godot's: an arm with a lettered dot for each positive axis, a plain dot for each negative one.
// Clicking a dot looks along that axis from its side (X: from +x, the Right view; -X: Left; ...).
std::optional<OrbitView> Viewport3D::drawCompass(const OrbitCamera &camera, CanvasPoint origin, CanvasPoint size,
                                                 CanvasPoint mouse)
{
    ImDrawList *draw = ImGui::GetWindowDrawList();
    const float r = 28.0f, dot_ = 8.0f;
    const ImVec2 centre{origin.x + size.x - r - 16, origin.y + r + 16};
    const OrbitAxes a = camera.axes();
    struct Arm
    {
        Vec3f axis;
        ImU32 colour;
        const char *name; // nullptr: a negative axis
        OrbitView view;
        float depth;
        ImVec2 tip;
    } arms[6] = {{{1, 0, 0}, AXIS_X, "X", OrbitView::Right, 0, {}},   {{0, 1, 0}, AXIS_Y, "Y", OrbitView::Top, 0, {}},
                 {{0, 0, 1}, AXIS_Z, "Z", OrbitView::Front, 0, {}},   {{-1, 0, 0}, AXIS_X, nullptr, OrbitView::Left, 0, {}},
                 {{0, -1, 0}, AXIS_Y, nullptr, OrbitView::Bottom, 0, {}}, {{0, 0, -1}, AXIS_Z, nullptr, OrbitView::Back, 0, {}}};
    for (Arm &arm : arms)
    {
        arm.depth = dot(arm.axis, a.back); // towards the viewer: drawn last, picked first
        arm.tip = {centre.x + dot(arm.axis, a.right) * r, centre.y - dot(arm.axis, a.up) * r};
    }
    std::sort(std::begin(arms), std::end(arms), [](const Arm &p, const Arm &q) { return p.depth < q.depth; });
    const Arm *hovered = nullptr;
    for (const Arm &arm : arms)
        if (std::hypot(mouse.x - arm.tip.x, mouse.y - arm.tip.y) <= dot_ + 1)
            hovered = &arm; // the last one: the nearest the viewer
    const bool inside = std::hypot(mouse.x - centre.x, mouse.y - centre.y) <= r + dot_ + 4;
    draw->AddCircleFilled(centre, r + dot_ + 2, withAlpha(monitor_style::PANEL, inside ? 200 : 130));
    for (const Arm &arm : arms)
    {
        const bool lit = &arm == hovered;
        if (arm.name)
        {
            draw->AddLine(centre, arm.tip, arm.colour, 2.0f);
            draw->AddCircleFilled(arm.tip, dot_, lit ? monitor_style::INK : arm.colour);
            const ImVec2 t = ImGui::CalcTextSize(arm.name);
            draw->AddText({arm.tip.x - t.x / 2, arm.tip.y - t.y / 2}, monitor_style::SUNK, arm.name);
        }
        else
        {
            draw->AddCircleFilled(arm.tip, dot_ - 1, withAlpha(arm.colour, lit ? 255 : 90));
            draw->AddCircle(arm.tip, dot_ - 1, arm.colour, 0, 1.5f);
        }
    }
    if (!hovered)
        return std::nullopt;
    static const char *const NAMES[] = {"front", "back", "right", "left", "top", "bottom"};
    ImGui::SetTooltip("Look from the %s", NAMES[int(hovered->view)]);
    return hovered->view;
}

void Viewport3D::boxCorners(CanvasPoint mouse, CanvasPoint origin, CanvasPoint &mn, CanvasPoint &mx) const
{
    const CanvasPoint to{mouse.x - origin.x, mouse.y - origin.y};
    mn = {std::min(boxFrom_.x, to.x), std::min(boxFrom_.y, to.y)};
    mx = {std::max(boxFrom_.x, to.x), std::max(boxFrom_.y, to.y)};
}

void Viewport3D::drawMarkers(const OrbitCamera &camera, const Node &node, const std::vector<const Node *> &selected,
                             CanvasPoint origin, CanvasPoint size, CanvasPoint mouse, Node *&under,
                             float &underDistance, std::vector<Node *> *boxed)
{
    const Node3D *n3 = node.as<Node3D>();
    if (n3 && !n3->isVisibleInTree())
        return;
    const MeshInstance3D *mesh = node.as<MeshInstance3D>();
    if (n3 && !(mesh && mesh->mesh))
    {
        float x, y;
        if (camera.project(toVec(n3->globalPosition()), size.x, size.y, x, y))
        {
            ImDrawList *draw = ImGui::GetWindowDrawList();
            const ImVec2 p = at(origin, x, y);
            const bool chosen = std::find(selected.begin(), selected.end(), &node) != selected.end();
            const char *letter = node.as<Camera3D>() ? "C" : node.as<DirectionalLight3D>() ? "L" : nullptr;
            const float r = letter ? MARKER_RADIUS + 2 : MARKER_RADIUS - 1;
            draw->AddCircleFilled(p, r, chosen ? THREE_D : withAlpha(monitor_style::PANEL, 220));
            draw->AddCircle(p, r, THREE_D, 0, 1.5f);
            if (letter)
            {
                const ImVec2 t = ImGui::CalcTextSize(letter);
                draw->AddText({p.x - t.x / 2, p.y - t.y / 2}, chosen ? monitor_style::SUNK : THREE_D, letter);
            }
            const float d = std::hypot(origin.x + x - mouse.x, origin.y + y - mouse.y);
            if (d <= r + 3 && d < underDistance)
            {
                under = const_cast<Node *>(&node);
                underDistance = d;
            }
            if (boxed)
            {
                CanvasPoint mn, mx;
                boxCorners(mouse, origin, mn, mx);
                if (x >= mn.x && x <= mx.x && y >= mn.y && y <= mx.y)
                    boxed->push_back(const_cast<Node *>(&node));
            }
        }
    }
    for (const Node &child : node.children())
        drawMarkers(camera, child, selected, origin, size, mouse, under, underDistance, boxed);
}

void Viewport3D::drawSelectedGizmo(const OrbitCamera &camera, const Node &selected, CanvasPoint origin,
                                   CanvasPoint size, bool withAxes)
{
    const Node3D *n3 = selected.as<Node3D>();
    if (!n3)
        return;
    ImDrawList *draw = ImGui::GetWindowDrawList();
    const Transform3D &t = n3->globalTransform();
    auto line = [&](Vec3f a, Vec3f b, ImU32 colour, float thickness) {
        float x0, y0, x1, y1;
        if (camera.projectLine(a, b, size.x, size.y, x0, y0, x1, y1))
            draw->AddLine(at(origin, x0, y0), at(origin, x1, y1), colour, thickness);
    };
    const Vec3f o = toVec(t.origin);
    if (const Camera3D *c = selected.as<Camera3D>())
    {
        // What it sees, to 3 m (or its zFar): the DS screen's 4:3.
        const float depth = std::min(toFloat(c->zFar), 3.0f);
        float halfH = c->projection == CameraProjection::Orthogonal
                          ? toFloat(c->size) / 2
                          : depth * std::tan(float(c->fov) * 3.14159265f / 32768.0f);
        const float halfW = halfH * 4.0f / 3.0f;
        Vec3f corner[4];
        for (int k = 0; k < 4; k++)
            corner[k] = apply(t, {k & 1 ? halfW : -halfW, k & 2 ? halfH : -halfH, -depth});
        const bool ortho = c->projection == CameraProjection::Orthogonal;
        for (int k = 0; k < 4; k++)
            line(ortho ? apply(t, {k & 1 ? halfW : -halfW, k & 2 ? halfH : -halfH, 0}) : o, corner[k], THREE_D, 1.5f);
        line(corner[0], corner[1], THREE_D, 1.5f);
        line(corner[1], corner[3], THREE_D, 1.5f);
        line(corner[3], corner[2], THREE_D, 1.5f);
        line(corner[2], corner[0], THREE_D, 1.5f);
        // Its up: a small triangle over the top edge.
        const Vec3f up = apply(t, {0, halfH * 1.35f, -depth});
        line(corner[2], up, THREE_D, 1.5f);
        line(corner[3], up, THREE_D, 1.5f);
    }
    else if (const DirectionalLight3D *light = selected.as<DirectionalLight3D>())
    {
        // Where the light goes: an arrow from the node.
        const Vec3f d = toVec(light->direction());
        const float len = std::sqrt(dot(d, d));
        if (len > 0)
        {
            const Vec3f tip = o + d * (1.5f / len);
            line(o, tip, rgb(0xffe08a), 2.0f);
            float tx, ty, bx, by;
            if (camera.projectLine(o, tip, size.x, size.y, bx, by, tx, ty))
            {
                const float dx = tx - bx, dy = ty - by, l = std::max(std::hypot(dx, dy), 1.0f);
                const float ux = dx / l, uy = dy / l;
                draw->AddTriangleFilled(at(origin, tx + ux * 8, ty + uy * 8), at(origin, tx - uy * 6, ty + ux * 6),
                                        at(origin, tx + uy * 6, ty - ux * 6), rgb(0xffe08a));
            }
        }
    }
    // Its own axes, half a metre each (not under a tool's handles).
    if (!withAxes)
        return;
    const Basis &b = t.basis;
    auto unit = [](Vector3 v) {
        const Vec3f f = toVec(v);
        const float l = std::sqrt(dot(f, f));
        return l > 0 ? f * (0.5f / l) : f;
    };
    line(o, o + unit(b.x), AXIS_X, 2.0f);
    line(o, o + unit(b.y), AXIS_Y, 2.0f);
    line(o, o + unit(b.z), AXIS_Z, 2.0f);
}

std::optional<Node *> Viewport3D::drawThroughCamera(PreviewScene &preview, CanvasTextures &textures,
                                                    ScreensPicture &screens, CanvasPoint origin, CanvasPoint size)
{
    ImDrawList *draw = ImGui::GetWindowDrawList();
    constexpr int W = DisplayEmulator::WIDTH, H = DisplayEmulator::HEIGHT;
    const bool redrawn = screens.render(preview);
    const int scale = std::max(1, int(std::min(size.x / W, size.y / H)));
    const float left = origin.x + std::floor((size.x - float(W * scale)) / 2);
    const float top = origin.y + std::floor((size.y - float(H * scale)) / 2);
    const int main = int(Engine::Main);
    if (SDL_Texture *t = textures.screen(main, screens.pixels(main), W, H, redrawn))
        draw->AddImage(ImTextureRef(ImTextureID(reinterpret_cast<intptr_t>(t))), {left, top},
                       {left + float(W * scale), top + float(H * scale)});
    draw->AddRect({left - 1, top - 1}, {left + float(W * scale) + 1, top + float(H * scale) + 1},
                  withAlpha(monitor_style::TOP, 160));
    cameraOverride_ = !preview.root() || !Camera3D::currentIn(*preview.root());
    if (cameraOverride_)
        draw->AddText({left + 6, top + 4}, monitor_style::WARN, "No Camera3D in the scene: the DS draws no 3D");
    if (!ImGui::IsItemHovered() || !ImGui::IsMouseClicked(0))
        return std::nullopt;
    const ImVec2 m = ImGui::GetIO().MousePos;
    const int px = int((m.x - left) / float(scale)), py = int((m.y - top) / float(scale));
    if (px < 0 || py < 0 || px >= W || py >= H)
        return nullptr;
    const ThreeDPixel &p = preview_platform::display().rendering().pixel(px, py);
    return const_cast<Node *>(preview.callOwner(p.source));
}

View3DResult Viewport3D::draw(OrbitCamera &camera, bool &throughCamera, PreviewScene &preview, Node *selected,
                              const View3DTools &tools, CanvasTextures &textures, ScreensPicture &screens,
                              CanvasPoint origin, CanvasPoint size)
{
    // The canvas's own button is the last item until the menu's are drawn, last of all.
    View3DResult result;
    if (throughCamera)
    {
        flying_ = false;
        if (dragging())
            cancelDrag(preview);
        result.picked = drawThroughCamera(preview, textures, screens, origin, size);
    }
    else
        result = drawFreeView(camera, preview, selected, tools, textures, origin, size);
    drawViewMenu(camera, throughCamera, preview, selected, origin);
    if (NavigationRegion3D *region = selected && !throughCamera ? selected->as<NavigationRegion3D>() : nullptr)
        navigation_.drawBar(*region, {origin.x + 8, origin.y + 8 + ImGui::GetFrameHeight() + editor_metrics::inGroup()});
    return result;
}

namespace {

Transform3DValues valuesOf(const Node3D &n)
{
    auto degrees = [](int binaryRadians) { return float(binaryRadians) * 360.0f / 32768.0f; };
    Transform3DValues v;
    v.position = toVec(n.position);
    v.rotation = {degrees(n.rotation.x), degrees(n.rotation.y), degrees(n.rotation.z)};
    v.scale = toVec(n.scale);
    return v;
}

void setValues(Node3D &n, const Transform3DValues &v)
{
    auto fx = [](float f) { return fx12::fromRaw(int32_t(std::lround(double(f) * 4096.0))); };
    auto turn = [](float d) { return int(std::lround(double(d) * 32768.0 / 360.0)); };
    n.position = {fx(v.position.x), fx(v.position.y), fx(v.position.z)};
    n.rotation = {turn(v.rotation.x), turn(v.rotation.y), turn(v.rotation.z)};
    n.scale = {fx(v.scale.x), fx(v.scale.y), fx(v.scale.z)};
}

Affine3f affineOf(const Transform3D &t)
{
    return {Matrix3f::fromColumns(toVec(t.basis.x), toVec(t.basis.y), toVec(t.basis.z)), toVec(t.origin)};
}

const char *handleVerb(Gizmo3DHandle h)
{
    return h >= Gizmo3DHandle::ScaleX ? "Scale" : h >= Gizmo3DHandle::RotateX ? "Rotate" : "Move";
}

} // namespace

OrderedJson Viewport3D::movedPosition(const Node3D &node, Vec3f step)
{
    return TransformGizmo3D::positionValue(toVec(node.position) +
                                           affineOf(node.parentTransform()).linear.inverse() * step);
}

void Viewport3D::cancelDrag(PreviewScene &preview)
{
    boxing_ = false;
    if (!gizmo_.dragging())
        return;
    if (gizmoNode_)
        setValues(*gizmoNode_, gizmo_.startValues());
    for (const Follower &f : followers_)
        setValues(*f.node, f.start);
    followers_.clear();
    gizmo_.end();
    gizmoNode_ = nullptr;
    preview.update();
}

void Viewport3D::drawGizmoShapes(const std::vector<GizmoShape> &shapes, CanvasPoint origin, Gizmo3DHandle lit) const
{
    ImDrawList *draw = ImGui::GetWindowDrawList();
    const ImU32 AXES[4] = {AXIS_X, AXIS_Y, AXIS_Z, rgb(0xd8d8d8)};
    const float s = ImGui::GetFontSize() / 16.0f; // the UI scale
    auto p = [&](CanvasPoint c) { return ImVec2{origin.x + c.x, origin.y + c.y}; };
    for (const GizmoShape &shape : shapes)
    {
        const bool hot = shape.handle == lit;
        const ImU32 colour = hot ? monitor_style::INK : AXES[shape.axis];
        switch (shape.form)
        {
        case GizmoShape::Form::Arrow:
        {
            const ImVec2 a = p(shape.points[0]), b = p(shape.points[1]);
            const float dx = b.x - a.x, dy = b.y - a.y, l = std::max(std::hypot(dx, dy), 1.0f);
            const float ux = dx / l, uy = dy / l, head = 11 * s, half = 5 * s;
            draw->AddLine(a, {b.x - ux * head * 0.5f, b.y - uy * head * 0.5f}, colour, (hot ? 3.5f : 2.5f) * s);
            draw->AddTriangleFilled({b.x + ux * head * 0.3f, b.y + uy * head * 0.3f},
                                    {b.x - ux * head * 0.7f - uy * half, b.y - uy * head * 0.7f + ux * half},
                                    {b.x - ux * head * 0.7f + uy * half, b.y - uy * head * 0.7f - ux * half}, colour);
            break;
        }
        case GizmoShape::Form::Square:
        {
            ImVec2 q[4];
            for (int k = 0; k < 4; k++)
                q[k] = p(shape.points[size_t(k)]);
            draw->AddQuadFilled(q[0], q[1], q[2], q[3], withAlpha(colour, hot ? 170 : 90));
            draw->AddQuad(q[0], q[1], q[2], q[3], colour, 1.5f * s);
            break;
        }
        case GizmoShape::Form::Ring:
        {
            const size_t n = shape.points.size();
            const bool view = shape.handle == Gizmo3DHandle::RotateView;
            for (size_t k = 0; k < n; k++)
            {
                const size_t next = (k + 1) % n;
                const bool front = shape.nearSide[k] && shape.nearSide[next];
                const ImU32 c = front ? withAlpha(colour, view && !hot ? 150 : 255) : withAlpha(colour, hot ? 160 : 70);
                draw->AddLine(p(shape.points[k]), p(shape.points[next]), c, (front ? (hot ? 3.5f : 2.5f) : 1.2f) * s);
            }
            break;
        }
        case GizmoShape::Form::ScaleArm:
        {
            const ImVec2 a = p(shape.points[0]), b = p(shape.points[1]);
            const float half = 4.5f * s;
            draw->AddLine(a, b, colour, (hot ? 3.5f : 2.5f) * s);
            draw->AddRectFilled({b.x - half, b.y - half}, {b.x + half, b.y + half}, colour);
            break;
        }
        case GizmoShape::Form::Centre:
        {
            const ImVec2 c = p(shape.points[0]);
            const float half = 5.5f * s;
            draw->AddRectFilled({c.x - half, c.y - half}, {c.x + half, c.y + half}, withAlpha(colour, hot ? 255 : 210));
            draw->AddRect({c.x - half, c.y - half}, {c.x + half, c.y + half}, monitor_style::SUNK, 0, 0, 1.0f);
            break;
        }
        }
    }
}

bool Viewport3D::handleGizmo(const OrbitCamera &camera, PreviewScene &preview, Node3D &node, const View3DTools &tools,
                             CanvasPoint origin, CanvasPoint size, View3DResult &result)
{
    const ImVec2 m = ImGui::GetIO().MousePos;
    const CanvasPoint mouse{m.x - origin.x, m.y - origin.y};
    const float arm = std::round(ImGui::GetFontSize() * 4.5f);
    if (!gizmo_.dragging())
        gizmo_.place(affineOf(node.parentTransform()), valuesOf(node));
    const Gizmo3DTool tool = gizmo_.dragging() ? (gizmo_.handle() >= Gizmo3DHandle::ScaleX    ? Gizmo3DTool::Scale
                                                  : gizmo_.handle() >= Gizmo3DHandle::RotateX ? Gizmo3DTool::Rotate
                                                                                              : Gizmo3DTool::Move)
                                               : tools.tool;
    const std::vector<GizmoShape> shapes = gizmo_.shapes(tool, tools.localAxes, camera, size.x, size.y, arm);
    const bool free = ImGui::IsItemHovered() && !flying_ && !panningWithSpace_ && !ImGui::IsKeyDown(ImGuiKey_Space);
    const Gizmo3DHandle hovered = free && !gizmo_.dragging() ? TransformGizmo3D::pick(shapes, mouse) : Gizmo3DHandle::None;

    if (!gizmo_.dragging() && hovered != Gizmo3DHandle::None && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        gizmo_.begin(hovered, tools.localAxes, camera, size.x, size.y, mouse);
        gizmoNode_ = &node;
        gizmoValues_ = gizmo_.startValues();
        gizmoFrom_ = mouse;
        gizmoMoved_ = false;
        followers_.clear();
        for (Node3D *f : tools.followers)
            followers_.push_back({f, affineOf(f->parentTransform()), valuesOf(*f)});
    }
    if (gizmo_.dragging())
    {
        // A click is not a drag: nothing changes until the mouse has gone a few pixels.
        if (!gizmoMoved_ && std::hypot(mouse.x - gizmoFrom_.x, mouse.y - gizmoFrom_.y) >= 3.0f)
            gizmoMoved_ = true;
        if (gizmoMoved_ && gizmoNode_ == &node)
        {
            gizmoValues_ = gizmo_.drag(camera, size.x, size.y, mouse, tools.snap);
            setValues(node, gizmoValues_);
            for (const Follower &f : followers_)
                setValues(*f.node, gizmo_.follow(f.parent, f.start, gizmoValues_));
            preview.update();
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            result.gizmoFinished = true;
            result.changes = gizmo_.changes(gizmoValues_, node.name(), result.label);
            // Only what the drag changes: a follower's other values may not be rounded as the file's are.
            if (!result.changes.empty())
                for (const Follower &f : followers_)
                {
                    const Transform3DValues now = gizmo_.follow(f.parent, f.start, gizmoValues_);
                    OrderedJson changes = OrderedJson::object();
                    if (result.changes.contains("position"))
                        changes["position"] = TransformGizmo3D::positionValue(now.position);
                    if (result.changes.contains("rotation"))
                        changes["rotation"] = TransformGizmo3D::rotationValue(now.rotation);
                    if (result.changes.contains("scale"))
                        changes["scale"] = TransformGizmo3D::scaleValue(now.scale);
                    result.followerChanges.push_back(std::move(changes));
                }
            followers_.clear();
            gizmo_.end();
            gizmoNode_ = nullptr;
        }
    }
    drawGizmoShapes(shapes, origin, gizmo_.dragging() ? gizmo_.handle() : hovered);
    if (hovered != Gizmo3DHandle::None)
        ImGui::SetTooltip("%s%s", handleVerb(hovered),
                             tools.snap.on ? "" : "  (snapping off: Ctrl or the Snap button turns it on)");
    return gizmo_.dragging() || hovered != Gizmo3DHandle::None || result.gizmoFinished;
}

Vec3f Viewport3D::dropPoint(const OrbitCamera &camera, CanvasPoint origin, CanvasPoint size, CanvasPoint mouse,
                            const Snap3D &snap) const
{
    const float x = mouse.x - origin.x, y = mouse.y - origin.y;
    Vec3f from, direction;
    camera.ray(x, y, size.x, size.y, from, direction);
    // The surface drawn under the cursor: its distance in front of the eye, along the ray.
    const float depth = renderer_.depthAt(int(x) / scale_, int(y) / scale_);
    const float forward = -dot(direction, camera.axes().back);
    Vec3f at;
    bool ground = false;
    if (std::isfinite(depth) && forward > 1e-4f)
        at = from + direction * (depth / forward);
    else if (direction.y < -1e-4f && -from.y / direction.y < 1000.0f)
    {
        at = from + direction * (-from.y / direction.y);
        ground = true;
    }
    else
        at = from + direction * 5.0f;
    auto step = [&](float v) { return snap.on && snap.metres > 0 ? std::round(v / snap.metres) * snap.metres : v; };
    at.x = step(at.x);
    at.z = step(at.z);
    if (ground)
        at.y = 0;
    return at;
}

bool Viewport3D::DrawnFrom::sameAs(const DrawnFrom &o) const
{
    // The view point's transform and projection are fixed-point numbers only (no padding).
    return root == o.root && changes == o.changes && selected == o.selected && alsoSelected == o.alsoSelected &&
           width == o.width &&
           height == o.height && textures == o.textures &&
           std::memcmp(&view.transform, &o.view.transform, sizeof view.transform) == 0 &&
           std::memcmp(&view.projection, &o.view.projection, sizeof view.projection) == 0 &&
           view.orthographic == o.view.orthographic && view.zNear == o.view.zNear && view.zFar == o.view.zFar &&
           view.size == o.view.size;
}

View3DResult Viewport3D::drawFreeView(OrbitCamera &camera, PreviewScene &preview, Node *selected,
                                      const View3DTools &tools, CanvasTextures &textures, CanvasPoint origin,
                                      CanvasPoint size)
{
    View3DResult result;
    ImDrawList *draw = ImGui::GetWindowDrawList();
    navigate(camera, size);

    // A pixel budget: a canvas bigger than it (a high-DPI screen) is drawn at a whole fraction of its
    // size and enlarged pixel for pixel. Fixed for a canvas size, so it never changes while orbiting.
    scale_ = 1;
    while (int64_t(size.x / float(scale_)) * int64_t(size.y / float(scale_)) > PIXEL_BUDGET)
        scale_++;
    const int scale = scale_;
    const int w = std::max(1, int(size.x) / scale), h = std::max(1, int(size.y) / scale);
    if (const Node *root = preview.root())
    {
        const DisplayEmulator &emu = preview_platform::display();
        // Nothing the picture is made from changed (the camera, the preview's nodes, the selection, the
        // size)? Then the list, the lines and the outline needn't be made again to find that out. A
        // selected region or path draws lines that follow the mouse: always made then.
        const DrawnFrom now{root, preview.changes(), selected, tools.alsoSelected, w, h, emu.textureMemory().data(), camera.viewPoint(w, h)};
        const bool toolLines = selected && (selected->as<NavigationRegion3D>() || selected->as<Path3D>());
        const bool same = drawnFrom_ && !toolLines && drawnFrom_->sameAs(now);
        drawnFrom_ = now;
        bool changed = false;
        const auto start = std::chrono::steady_clock::now();
        if (!same)
        {
            try
            {
                std::vector<const Node *> outlined;
                if (selected)
                    meshesUnder(*selected, outlined);
                for (const Node *n : tools.alsoSelected)
                    meshesUnder(*n, outlined);
                std::vector<ViewLine> lines = viewGridLines(camera, float(w), float(h));
                const std::vector<ViewLine> shapes = collisionShapeLines(*root, selected, camera, float(w), float(h));
                lines.insert(lines.end(), shapes.begin(), shapes.end());
                if (NavigationRegion3D *region = selected ? selected->as<NavigationRegion3D>() : nullptr)
                    navigation_.addLines(*region, camera, float(w), float(h), lines);
                PathTool3D::addLines(*root, selected, camera, float(w), float(h), lines);
                changed = renderer_.render(*root, now.view, w, h, emu.textureMemory().data(),
                                           emu.texturePalettes().data(), outlined, OUTLINE_ARGB, lines);
            }
            catch (const EnginePanic &)
            {
                // Reported when the scene loaded; the view shows what it can.
            }
        }
        if (changed)
            renderMillis_ = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (renderer_.width() == w && renderer_.height() == h)
            if (SDL_Texture *t = textures.view3D(CanvasTextures::VIEW_3D_CANVAS, renderer_.pixels(), w, h, changed))
                draw->AddImage(ImTextureRef(ImTextureID(reinterpret_cast<intptr_t>(t))), {origin.x, origin.y},
                               {origin.x + float(w * scale), origin.y + float(h * scale)});
    }

    const ImVec2 m = ImGui::GetIO().MousePos;
    Node *marker = nullptr;
    float markerDistance = FLT_MAX;
    Node3D *handled = selected && tools.gizmo && tools.editable ? selected->as<Node3D>() : nullptr;
    if (gizmo_.dragging() && gizmoNode_ != handled)
        cancelDrag(preview); // the selection went away under the drag
    bool gizmoBusy = false;
    // The box ends when the button goes up; its markers are found as they are drawn.
    const bool boxDone = boxing_ && !ImGui::IsMouseDown(ImGuiMouseButton_Left);
    std::vector<Node *> boxed;
    std::vector<const Node *> chosen = tools.alsoSelected;
    if (selected)
        chosen.push_back(selected);
    if (const Node *root = preview.root())
    {
        if (selected)
            drawSelectedGizmo(camera, *selected, origin, size, !handled);
        drawMarkers(camera, *root, chosen, origin, size, {m.x, m.y}, marker, markerDistance, boxDone ? &boxed : nullptr);
        // A path's points and handles take the mouse before the transform gizmo (they sit on the curve).
        if (Path3D *path = selected && !boxing_ ? selected->as<Path3D>() : nullptr)
        {
            const auto pointAt = [&](CanvasPoint p) { return dropPoint(camera, origin, size, p, Snap3D{}); };
            gizmoBusy = paths_.handleMouse(*path, camera, origin, size, ImGui::IsItemHovered(), tools.editable, pointAt,
                                           result.changes, result.label);
            result.gizmoFinished = result.gizmoFinished || !result.changes.empty();
        }
        if (handled && !gizmoBusy && !boxing_)
            gizmoBusy = handleGizmo(camera, preview, *handled, tools, origin, size, result);
        // A region's brush (the bar's Paint, when it may be changed) and path preview (Ctrl+click).
        NavigationRegion3D *region = selected ? selected->as<NavigationRegion3D>() : nullptr;
        if (region && !gizmoBusy && !boxing_)
        {
            const auto pointAt = [&](CanvasPoint p) { return dropPoint(camera, origin, size, p, Snap3D{}); };
            gizmoBusy = navigation_.handleMouse(*region, ImGui::IsItemHovered(), tools.editable, pointAt,
                                                result.changes, result.label);
            result.gizmoFinished = result.gizmoFinished || !result.changes.empty();
        }
    }
    if (boxing_)
    {
        CanvasPoint mn, mx;
        boxCorners({m.x, m.y}, origin, mn, mx);
        const ImVec2 a = at(origin, mn.x, mn.y), b = at(origin, mx.x, mx.y);
        draw->AddRectFilled(a, b, withAlpha(monitor_style::BOTTOM, 40));
        draw->AddRect(a, b, monitor_style::BOTTOM);
        if (!boxDone)
            return result;
        boxing_ = false;
        if (mx.x - mn.x < 3 && mx.y - mn.y < 3)
            return result; // a click on empty space, handled on the press
        const int x0 = std::max(int(mn.x) / scale, 0), x1 = std::min(int(mx.x) / scale, w - 1);
        const int y0 = std::max(int(mn.y) / scale, 0), y1 = std::min(int(mx.y) / scale, h - 1);
        std::set<const Node *> seen;
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++)
                if (const Node *owner = renderer_.ownerAt(x, y); owner && seen.insert(owner).second)
                    boxed.push_back(const_cast<Node *>(owner));
        result.boxed = std::move(boxed);
        result.adds = boxAdds_;
        return result;
    }
    const std::optional<OrbitView> compassView = drawCompass(camera, origin, size, {m.x, m.y});

    if (gizmoBusy || flying_ || panningWithSpace_ || ImGui::IsKeyDown(ImGuiKey_Space) || !ImGui::IsItemHovered() ||
        !ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        return result;
    if (compassView)
    {
        camera.setView(*compassView); // the compass turns the view; the selection stays
        return result;
    }
    if (marker)
        result.picked = marker;
    else
        result.picked = const_cast<Node *>(renderer_.ownerAt(int(m.x - origin.x) / scale, int(m.y - origin.y) / scale));
    result.adds = ImGui::GetIO().KeyShift;
    if (!*result.picked && (!tools.gizmo || result.adds))
    {
        boxing_ = true;
        boxAdds_ = result.adds;
        boxFrom_ = {m.x - origin.x, m.y - origin.y};
    }
    return result;
}

std::string Viewport3D::status(const OrbitCamera &camera, bool throughCamera) const
{
    char line[160];
    if (gizmo_.dragging())
    {
        // What the drag makes of the node, as the inspector will show it.
        const Gizmo3DHandle h = gizmo_.handle();
        const Vec3f v = h >= Gizmo3DHandle::ScaleX    ? gizmoValues_.scale
                        : h >= Gizmo3DHandle::RotateX ? gizmoValues_.rotation
                                                      : gizmoValues_.position;
        std::snprintf(line, sizeof line, "%s   x %g   y %g   z %g%s", handleVerb(h), double(v.x), double(v.y),
                      double(v.z), h >= Gizmo3DHandle::ScaleX ? "" : h >= Gizmo3DHandle::RotateX ? "  degrees" : "  m");
        return line;
    }
    if (throughCamera)
        std::snprintf(line, sizeof line, "the scene's Camera3D, as the DS shows it");
    else
        std::snprintf(line, sizeof line, "%s   %d polygons   drawn in %.1f ms   %d x %d%s",
                      camera.orthogonal ? "orthogonal" : "perspective", renderer_.polygons(), double(renderMillis_),
                      renderer_.width(), renderer_.height(),
                      scale_ == 2 ? " (half size: a big canvas)" : scale_ > 2 ? " (a fraction: a big canvas)" : "");
    return line;
}
