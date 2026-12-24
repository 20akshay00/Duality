#include "editor/canvas/view_2d/gizmos/sound_range_gizmo.h"

#include "duality/nodes/audio/audio_stream_player2d.h"
#include "editor/canvas/view_2d/gizmos/shape_geometry.h"

#include <algorithm>
#include <cmath>

namespace {

float toFloat(fx12 v) { return float(v.raw()) / 4096.0f; }
CanvasPoint centreOf(const AudioStreamPlayer2D &p)
{
    const Vector2 at = p.globalPosition();
    return {toFloat(at.x), toFloat(at.y)};
}
CanvasPoint handleOf(const AudioStreamPlayer2D &p)
{
    const CanvasPoint c = centreOf(p);
    return {c.x + toFloat(p.maxDistance), c.y};
}

} // namespace

void SoundRangeGizmo::draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const
{
    const AudioStreamPlayer2D *p = node.as<AudioStreamPlayer2D>();
    if (!p)
        return;
    const ImU32 c = selected ? gizmo_style::SOUND : gizmo_style::faint(gizmo_style::SOUND);
    const CanvasPoint middle = canvas.screen(centreOf(*p));
    canvas.draw->AddCircle({middle.x, middle.y}, toFloat(p->maxDistance) * canvas.zoom(), c, 0, selected ? 2.0f : 1.0f);
    canvas.draw->AddCircleFilled({middle.x, middle.y}, 3, c);
    if (selected)
        gizmo_style::drawHandle(canvas.draw, canvas.screen(handleOf(*p)), hoveredHandle == 0);
}

bool SoundRangeGizmo::bounds(const Node &node, CanvasPoint &min, CanvasPoint &max) const
{
    const AudioStreamPlayer2D *p = node.as<AudioStreamPlayer2D>();
    if (!p)
        return false;
    const CanvasPoint c = centreOf(*p);
    const float r = toFloat(p->maxDistance);
    min = {c.x - r, c.y - r};
    max = {c.x + r, c.y + r};
    return true;
}

int SoundRangeGizmo::handleAt(const GizmoCanvas &canvas, const Node &node, CanvasPoint mouse) const
{
    const AudioStreamPlayer2D *p = node.as<AudioStreamPlayer2D>();
    return p && gizmo_style::onHandle(canvas.screen(handleOf(*p)), mouse) ? 0 : -1;
}

void SoundRangeGizmo::begin(Node &node, int)
{
    if (const AudioStreamPlayer2D *p = node.as<AudioStreamPlayer2D>())
    {
        active_ = &node;
        start_ = toFloat(p->maxDistance);
    }
}

void SoundRangeGizmo::drag(Node &node, int, CanvasPoint world, int grid)
{
    AudioStreamPlayer2D *p = node.as<AudioStreamPlayer2D>();
    if (!p || &node != active_)
        return;
    const CanvasPoint c = centreOf(*p);
    const float step = float(std::max(grid, 1));
    const float radius = std::round(std::hypot(world.x - c.x, world.y - c.y) / step) * step;
    p->maxDistance = int(std::clamp(radius, 1.0f, 2048.0f));
}

OrderedJson SoundRangeGizmo::finish(Node &node, std::string &label, std::string &)
{
    OrderedJson values = OrderedJson::object();
    const AudioStreamPlayer2D *p = node.as<AudioStreamPlayer2D>();
    if (!p || &node != active_)
        return values;
    active_ = nullptr;
    if (toFloat(p->maxDistance) != start_)
        values["maxDistance"] = shapeNumber(toFloat(p->maxDistance));
    label = "Set sound range";
    return values;
}

void SoundRangeGizmo::cancel(Node &node)
{
    AudioStreamPlayer2D *p = node.as<AudioStreamPlayer2D>();
    if (!p || &node != active_)
        return;
    p->maxDistance = fx12::fromRaw(int32_t(std::lround(start_ * 4096.0f)));
    active_ = nullptr;
}
