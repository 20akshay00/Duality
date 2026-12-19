#include "editor/canvas/view_2d/gizmos/particles_gizmo.h"

#include "duality/nodes/2d/particles/particles2d.h"
#include "editor/canvas/view_2d/gizmos/shape_geometry.h"

#include <cmath>

namespace {

constexpr float ARROW = 24;                            // the direction arrow's length, world pixels
constexpr float TURN = 32768.0f;                       // binary radians in a turn
constexpr float PI = 3.14159265f;
enum Handle { DIRECTION, SHAPE };

float toFloat(fx12 v) { return float(v.raw()) / 4096.0f; }
fx12 toFx(float v) { return fx12::fromRaw(int32_t(std::lround(v * 4096.0f))); }
CanvasPoint along(int angle, float length)
{
    const float a = float(angle) * 2 * PI / TURN;
    return {std::cos(a) * length, std::sin(a) * length};
}
int degrees(int angle) { return int(std::lround(double(angle) * 360.0 / TURN)); }

// The shape handle's point in the node's space; false for a point emitter.
bool shapeHandle(const Particles2D &p, CanvasPoint &at)
{
    if (p.emissionShape == EmissionShape2D::Rectangle)
        at = {toFloat(p.emissionRectSize.x) / 2, toFloat(p.emissionRectSize.y) / 2};
    else if (p.emissionShape == EmissionShape2D::Circle)
        at = {toFloat(p.emissionRadius), 0};
    else
        return false;
    return true;
}

} // namespace

void ParticlesGizmo::draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const
{
    const Particles2D *p = node.as<Particles2D>();
    if (!p)
        return;
    const CanvasTransform t = CanvasTransform::of(*p);
    const ImU32 c = selected ? gizmo_style::PARTICLES : gizmo_style::faint(gizmo_style::PARTICLES);
    const float width = selected ? 2.0f : 1.0f;
    auto screen = [&](CanvasPoint local) {
        const CanvasPoint s = canvas.screen(t.apply(local));
        return ImVec2{s.x, s.y};
    };

    if (p->emissionShape == EmissionShape2D::Rectangle)
    {
        const float hw = toFloat(p->emissionRectSize.x) / 2, hh = toFloat(p->emissionRectSize.y) / 2;
        const ImVec2 corners[] = {screen({-hw, -hh}), screen({hw, -hh}), screen({hw, hh}), screen({-hw, hh})};
        canvas.draw->AddPolyline(corners, 4, c, ImDrawFlags_Closed, width);
    }
    else if (p->emissionShape == EmissionShape2D::Circle)
    {
        constexpr int SEGMENTS = 32;
        ImVec2 points[SEGMENTS];
        for (int i = 0; i < SEGMENTS; i++)
        {
            const CanvasPoint on = along(i * int(TURN) / SEGMENTS, toFloat(p->emissionRadius));
            points[i] = screen(on);
        }
        canvas.draw->AddPolyline(points, SEGMENTS, c, ImDrawFlags_Closed, width);
    }

    // The arrow, and the spread either side of it (shorter, so the arrow stands out).
    const ImVec2 from = screen({0, 0}), tip = screen(along(p->direction, ARROW));
    canvas.draw->AddLine(from, tip, c, width);
    if (p->spread > 0)
        for (int side : {-1, 1})
            canvas.draw->AddLine(from, screen(along(p->direction + side * p->spread, ARROW * 0.7f)),
                                 gizmo_style::faint(c), 1.0f);
    const float dx = tip.x - from.x, dy = tip.y - from.y, len = std::hypot(dx, dy);
    if (len > 8)
    {
        const float ux = dx / len, uy = dy / len, h = 7;
        canvas.draw->AddTriangleFilled(tip, {tip.x - ux * h - uy * h * 0.5f, tip.y - uy * h + ux * h * 0.5f},
                                       {tip.x - ux * h + uy * h * 0.5f, tip.y - uy * h - ux * h * 0.5f}, c);
    }
    if (!selected)
        return;
    gizmo_style::drawHandle(canvas.draw, {tip.x, tip.y}, hoveredHandle == DIRECTION);
    CanvasPoint at;
    if (shapeHandle(*p, at))
    {
        const ImVec2 s = screen(at);
        gizmo_style::drawHandle(canvas.draw, {s.x, s.y}, hoveredHandle == SHAPE, true);
    }
}

int ParticlesGizmo::handleAt(const GizmoCanvas &canvas, const Node &node, CanvasPoint mouse) const
{
    const Particles2D *p = node.as<Particles2D>();
    if (!p)
        return -1;
    const CanvasTransform t = CanvasTransform::of(*p);
    if (gizmo_style::onHandle(canvas.screen(t.apply(along(p->direction, ARROW))), mouse))
        return DIRECTION;
    CanvasPoint at;
    if (shapeHandle(*p, at) && gizmo_style::onHandle(canvas.screen(t.apply(at)), mouse))
        return SHAPE;
    return -1;
}

void ParticlesGizmo::begin(Node &node, int handle)
{
    if (Particles2D *p = node.as<Particles2D>())
    {
        active_ = &node;
        handle_ = handle;
        startDirection_ = p->direction;
        startRect_ = {toFloat(p->emissionRectSize.x), toFloat(p->emissionRectSize.y)};
        startRadius_ = toFloat(p->emissionRadius);
    }
}

void ParticlesGizmo::drag(Node &node, int handle, CanvasPoint world, int)
{
    Particles2D *p = node.as<Particles2D>();
    if (!p || &node != active_)
        return;
    const CanvasPoint local = CanvasTransform::of(*p).applyInverse(world);
    if (handle == DIRECTION)
    {
        if (local.x == 0 && local.y == 0)
            return;
        const double deg = std::round(std::atan2(double(local.y), double(local.x)) * 180.0 / double(PI));
        p->direction = int(std::lround(deg * double(TURN) / 360.0));
    }
    else if (p->emissionShape == EmissionShape2D::Rectangle)
        p->emissionRectSize = {toFx(std::round(std::fabs(local.x) * 2)), toFx(std::round(std::fabs(local.y) * 2))};
    else if (p->emissionShape == EmissionShape2D::Circle)
        p->emissionRadius = toFx(std::round(std::hypot(local.x, local.y)));
}

OrderedJson ParticlesGizmo::finish(Node &node, std::string &label, std::string &)
{
    OrderedJson values = OrderedJson::object();
    Particles2D *p = node.as<Particles2D>();
    if (!p || &node != active_)
        return values;
    active_ = nullptr;
    if (handle_ == DIRECTION)
    {
        if (p->direction != startDirection_)
            values["direction"] = degrees(p->direction);
        label = "Turn particle direction";
    }
    else if (p->emissionShape == EmissionShape2D::Rectangle)
    {
        const CanvasPoint now{toFloat(p->emissionRectSize.x), toFloat(p->emissionRectSize.y)};
        if (now.x != startRect_.x || now.y != startRect_.y)
            values["emissionRectSize"] = shapePoint(now);
        label = "Size emission rectangle";
    }
    else if (p->emissionShape == EmissionShape2D::Circle)
    {
        if (toFloat(p->emissionRadius) != startRadius_)
            values["emissionRadius"] = shapeNumber(toFloat(p->emissionRadius));
        label = "Size emission circle";
    }
    return values;
}

void ParticlesGizmo::cancel(Node &node)
{
    Particles2D *p = node.as<Particles2D>();
    if (!p || &node != active_)
        return;
    p->direction = startDirection_;
    p->emissionRectSize = {toFx(startRect_.x), toFx(startRect_.y)};
    p->emissionRadius = toFx(startRadius_);
    active_ = nullptr;
}
