#include "editor/canvas/view_2d/transform_tool.h"

#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/pc_tools/monitor/monitor_style.h"

#include <cmath>

namespace {

constexpr float ARROW = 56, RING = 48, GRAB = 7, PI = 3.14159265f;
constexpr ImU32 AXIS_X = IM_COL32(232, 92, 104, 255), AXIS_Y = IM_COL32(110, 200, 120, 255),
                HOVER = IM_COL32(255, 255, 255, 255);

float length(CanvasPoint p) { return std::sqrt(p.x * p.x + p.y * p.y); }
CanvasPoint minus(CanvasPoint a, CanvasPoint b) { return {a.x - b.x, a.y - b.y}; }
CanvasPoint unit(float x, float y)
{
    const float l = std::sqrt(x * x + y * y);
    return l > 1e-6f ? CanvasPoint{x / l, y / l} : CanvasPoint{1, 0};
}
float dot(CanvasPoint a, CanvasPoint b) { return a.x * b.x + a.y * b.y; }

float segmentDistance(CanvasPoint p, CanvasPoint a, CanvasPoint b)
{
    const CanvasPoint ab = minus(b, a), ap = minus(p, a);
    const float t = std::clamp(dot(ap, ab) / std::max(dot(ab, ab), 1e-6f), 0.0f, 1.0f);
    return length(minus(p, {a.x + ab.x * t, a.y + ab.y * t}));
}

// The node's own axes (global x and y directions), as unit vectors.
void axes(const CanvasTransform &t, CanvasPoint &u, CanvasPoint &v)
{
    u = unit(t.a, t.c);
    v = unit(t.b, t.d);
}

fx12 toFx(float v) { return fx12::fromRaw(int32_t(std::lround(double(v) * 4096.0))); }
float toFloat(fx12 v) { return float(v.raw()) / 4096.0f; }

OrderedJson number(double v)
{
    if (std::fabs(v - std::round(v)) < 1e-9)
        return OrderedJson(int64_t(std::llround(v)));
    return OrderedJson(v);
}

ImVec2 iv(CanvasPoint p) { return {p.x, p.y}; }

} // namespace

TransformHandle TransformTool::handleAt(const Node2D &node, const CanvasView &view, CanvasPoint origin,
                                        CanvasPoint mouse) const
{
    const CanvasTransform t = CanvasTransform::of(node);
    const CanvasPoint o = view.toScreen({t.x, t.y}, origin);
    const CanvasPoint d = minus(mouse, o);
    switch (tool)
    {
    case CanvasTool::Select:
        return TransformHandle::None;
    case CanvasTool::Move:
        if (std::fabs(d.x) <= GRAB && std::fabs(d.y) <= GRAB)
            return TransformHandle::Body;
        if (segmentDistance(mouse, o, {o.x + ARROW + 8, o.y}) <= GRAB)
            return TransformHandle::MoveX;
        if (segmentDistance(mouse, o, {o.x, o.y + ARROW + 8}) <= GRAB)
            return TransformHandle::MoveY;
        return TransformHandle::None;
    case CanvasTool::Rotate:
        return std::fabs(length(d) - RING) <= GRAB ? TransformHandle::Rotate : TransformHandle::None;
    case CanvasTool::Scale:
    {
        CanvasPoint u, v;
        axes(t, u, v);
        const CanvasPoint hx{o.x + u.x * ARROW, o.y + u.y * ARROW}, hy{o.x + v.x * ARROW, o.y + v.y * ARROW};
        const CanvasPoint hb{o.x + (u.x + v.x) * ARROW * 0.6f, o.y + (u.y + v.y) * ARROW * 0.6f};
        if (length(minus(mouse, hb)) <= GRAB + 2)
            return TransformHandle::ScaleBoth;
        if (length(minus(mouse, hx)) <= GRAB + 2)
            return TransformHandle::ScaleX;
        if (length(minus(mouse, hy)) <= GRAB + 2)
            return TransformHandle::ScaleY;
        return TransformHandle::None;
    }
    }
    return TransformHandle::None;
}

void TransformTool::drawHandles(ImDrawList *draw, const Node2D &node, const CanvasView &view, CanvasPoint origin,
                                TransformHandle hovered) const
{
    const CanvasTransform t = CanvasTransform::of(node);
    const CanvasPoint o = view.toScreen({t.x, t.y}, origin);
    auto colour = [&](TransformHandle h, ImU32 c) { return hovered == h || handle_ == h ? HOVER : c; };
    switch (tool)
    {
    case CanvasTool::Select:
        break;
    case CanvasTool::Move:
    {
        const ImU32 cx = colour(TransformHandle::MoveX, AXIS_X), cy = colour(TransformHandle::MoveY, AXIS_Y);
        draw->AddLine(iv(o), {o.x + ARROW, o.y}, cx, 2.0f);
        draw->AddTriangleFilled({o.x + ARROW + 10, o.y}, {o.x + ARROW, o.y - 5}, {o.x + ARROW, o.y + 5}, cx);
        draw->AddLine(iv(o), {o.x, o.y + ARROW}, cy, 2.0f);
        draw->AddTriangleFilled({o.x, o.y + ARROW + 10}, {o.x - 5, o.y + ARROW}, {o.x + 5, o.y + ARROW}, cy);
        const ImU32 cb = colour(TransformHandle::Body, monitor_style::TOP);
        draw->AddRect({o.x - 5, o.y - 5}, {o.x + 5, o.y + 5}, cb, 0, 0, 2.0f);
        break;
    }
    case CanvasTool::Rotate:
    {
        draw->AddCircle(iv(o), RING, colour(TransformHandle::Rotate, monitor_style::TOP), 48, 2.0f);
        CanvasPoint u, v;
        axes(t, u, v);
        draw->AddLine(iv(o), {o.x + u.x * RING, o.y + u.y * RING}, AXIS_X, 1.5f);
        break;
    }
    case CanvasTool::Scale:
    {
        CanvasPoint u, v;
        axes(t, u, v);
        const CanvasPoint hx{o.x + u.x * ARROW, o.y + u.y * ARROW}, hy{o.x + v.x * ARROW, o.y + v.y * ARROW};
        const CanvasPoint hb{o.x + (u.x + v.x) * ARROW * 0.6f, o.y + (u.y + v.y) * ARROW * 0.6f};
        const ImU32 cx = colour(TransformHandle::ScaleX, AXIS_X), cy = colour(TransformHandle::ScaleY, AXIS_Y);
        draw->AddLine(iv(o), iv(hx), cx, 2.0f);
        draw->AddLine(iv(o), iv(hy), cy, 2.0f);
        draw->AddRectFilled({hx.x - 5, hx.y - 5}, {hx.x + 5, hx.y + 5}, cx);
        draw->AddRectFilled({hy.x - 5, hy.y - 5}, {hy.x + 5, hy.y + 5}, cy);
        draw->AddRectFilled({hb.x - 5, hb.y - 5}, {hb.x + 5, hb.y + 5},
                            colour(TransformHandle::ScaleBoth, monitor_style::TOP));
        break;
    }
    }
}

void TransformTool::begin(Node2D &node, TransformHandle handle, CanvasPoint mouseWorld)
{
    node_ = &node;
    handle_ = handle;
    startMouse_ = mouseWorld;
    global_ = CanvasTransform::of(node);
    parent_ = CanvasTransform::parentOf(node);
    startGlobal_ = {global_.x, global_.y};
    startPosition_ = node.position;
    startRotation_ = node.rotation;
    startScale_ = node.scale;
}

void TransformTool::drag(CanvasPoint mouse, int snapGrid, bool angleSteps)
{
    if (!node_)
        return;
    Node2D &n = *node_;
    const CanvasPoint g = startGlobal_;
    switch (handle_)
    {
    case TransformHandle::Body:
    case TransformHandle::MoveX:
    case TransformHandle::MoveY:
    {
        float dx = mouse.x - startMouse_.x, dy = mouse.y - startMouse_.y;
        if (handle_ == TransformHandle::MoveX)
            dy = 0;
        if (handle_ == TransformHandle::MoveY)
            dx = 0;
        // Snap where the node ends up in the world (the grid is the world's), then express
        // that in its parent's space, in whole pixels.
        CanvasPoint target{g.x + dx, g.y + dy};
        if (snapGrid > 1)
        {
            if (handle_ != TransformHandle::MoveY)
                target.x = float(canvas_snap::toGrid(target.x, snapGrid));
            if (handle_ != TransformHandle::MoveX)
                target.y = float(canvas_snap::toGrid(target.y, snapGrid));
        }
        const CanvasPoint local = parent_.applyInverse(target);
        n.position = {canvas_snap::toPixel(local.x), canvas_snap::toPixel(local.y)};
        if (handle_ == TransformHandle::MoveX) // the other axis exactly as it was
            n.position.y = startPosition_.y;
        if (handle_ == TransformHandle::MoveY)
            n.position.x = startPosition_.x;
        break;
    }
    case TransformHandle::Rotate:
    {
        const float a0 = std::atan2(startMouse_.y - g.y, startMouse_.x - g.x);
        const float a1 = std::atan2(mouse.y - g.y, mouse.x - g.x);
        float degrees = float(startRotation_) * 360.0f / 32768.0f + (a1 - a0) * 180.0f / PI;
        degrees = angleSteps ? canvas_snap::angleStep(degrees, 15.0f) : std::round(degrees);
        n.rotation = int(std::lround(double(degrees) * 32768.0 / 360.0)) & 0x7FFF;
        break;
    }
    case TransformHandle::ScaleX:
    case TransformHandle::ScaleY:
    case TransformHandle::ScaleBoth:
    {
        CanvasPoint u, v;
        axes(global_, u, v);
        const CanvasPoint d0 = minus(startMouse_, g), d1 = minus(mouse, g);
        auto ratio = [](float now, float then) { return std::fabs(then) < 0.5f ? 1.0f : now / then; };
        float sx = toFloat(startScale_.x), sy = toFloat(startScale_.y);
        if (handle_ == TransformHandle::ScaleX)
            sx *= ratio(dot(d1, u), dot(d0, u));
        else if (handle_ == TransformHandle::ScaleY)
            sy *= ratio(dot(d1, v), dot(d0, v));
        else
        {
            const float r = ratio(length(d1), length(d0));
            sx *= r;
            sy *= r;
        }
        n.scale = {toFx(float(canvas_snap::scaleValue(sx))), toFx(float(canvas_snap::scaleValue(sy)))};
        break;
    }
    case TransformHandle::None:
        break;
    }
}

OrderedJson TransformTool::finish(std::string &label)
{
    OrderedJson values = OrderedJson::object();
    if (!node_)
        return values;
    const Node2D &n = *node_;
    const std::string name = n.name();
    if (n.position != startPosition_)
    {
        values["position"] = positionValue(n.position);
        label = "Move " + name;
    }
    if (n.rotation != startRotation_)
    {
        values["rotation"] = rotationValue(n.rotation);
        label = "Rotate " + name;
    }
    if (n.scale != startScale_)
    {
        values["scale"] = scaleValue(n.scale);
        label = "Scale " + name;
    }
    node_ = nullptr;
    handle_ = TransformHandle::None;
    return values;
}

void TransformTool::cancel()
{
    if (node_)
    {
        node_->position = startPosition_;
        node_->rotation = startRotation_;
        node_->scale = startScale_;
    }
    node_ = nullptr;
    handle_ = TransformHandle::None;
}

OrderedJson TransformTool::nudge(const Node2D &node, int dx, int dy)
{
    const CanvasTransform parent = CanvasTransform::parentOf(node);
    const CanvasTransform global = CanvasTransform::of(node);
    const CanvasPoint local = parent.applyInverse({global.x + float(dx), global.y + float(dy)});
    return positionValue({canvas_snap::toPixel(local.x), canvas_snap::toPixel(local.y)});
}

OrderedJson TransformTool::positionValue(Vector2 p)
{
    return OrderedJson::array({number(std::round(double(toFloat(p.x)) * 1000) / 1000),
                               number(std::round(double(toFloat(p.y)) * 1000) / 1000)});
}

OrderedJson TransformTool::rotationValue(int binaryRadians)
{
    const float degrees = canvas_snap::normaliseDegrees(float(binaryRadians) * 360.0f / 32768.0f);
    return number(std::round(double(degrees) * 100) / 100);
}

OrderedJson TransformTool::scaleValue(Vector2 s)
{
    return OrderedJson::array({number(canvas_snap::scaleValue(toFloat(s.x))), number(canvas_snap::scaleValue(toFloat(s.y)))});
}
