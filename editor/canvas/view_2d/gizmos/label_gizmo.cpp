#include "editor/canvas/view_2d/gizmos/label_gizmo.h"

#include "duality/nodes/2d/text/world_label2d.h"

#include <algorithm>

namespace {

constexpr ImU32 WIDTH_LINES = IM_COL32(120, 170, 255, 255);

float toFloat(fx12 v) { return float(v.raw()) / 4096.0f; }

// The box the text wraps in, from the label's position, and which side the handle moves. A Label's starts
// at its position; a WorldLabel2D's is placed about it by `align`.
struct WrapBox
{
    float x = 0, y = 0;                // the position
    float left = 0, right = 0;         // in the world
    float top = 0, bottom = 0;
    int side = 1;                      // the handle's: 1 right, -1 left
    int perPixel = 1;                  // width per pixel dragged (2 about the middle)
    int widest = 256;
};

bool wrapBox(const Node &node, WrapBox &out)
{
    const Label *label = node.as<Label>();
    if (!label)
        return false;
    const CanvasTransform t = CanvasTransform::of(*label);
    const Vector2 text = label->textSize();
    const bool inWorld = node.is<WorldLabel2D>();
    const float width = label->width > 0 ? float(label->width) : toFloat(text.x);
    const float height = std::max(toFloat(text.y), 8.0f);
    out.x = t.x;
    out.y = t.y;
    out.left = t.x;
    if (inWorld)
    {
        out.widest = SpriteText::MAX_WIDTH;
        out.side = label->align == Align::Right ? -1 : 1;
        out.perPixel = label->align == Align::Center ? 2 : 1;
        out.left = label->align == Align::Left ? t.x : label->align == Align::Right ? t.x - width : t.x - width / 2;
    }
    out.right = out.left + width;
    out.top = inWorld ? t.y - height / 2 : t.y;
    out.bottom = out.top + height;
    return true;
}

CanvasPoint handlePoint(const WrapBox &b) { return {b.side > 0 ? b.right : b.left, (b.top + b.bottom) / 2}; }

} // namespace

void LabelGizmo::draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const
{
    WrapBox b;
    if (!selected || !wrapBox(node, b))
        return;
    if (node.as<Label>()->width > 0)
        for (const float x : {b.left, b.right})
        {
            const CanvasPoint from = canvas.screen({x, b.top}), to = canvas.screen({x, b.bottom});
            canvas.draw->AddLine({from.x, from.y}, {to.x, to.y}, WIDTH_LINES, 1.5f);
        }
    gizmo_style::drawHandle(canvas.draw, canvas.screen(handlePoint(b)), hoveredHandle == 0, true);
}

int LabelGizmo::handleAt(const GizmoCanvas &canvas, const Node &node, CanvasPoint mouse) const
{
    WrapBox b;
    return wrapBox(node, b) && gizmo_style::onHandle(canvas.screen(handlePoint(b)), mouse) ? 0 : -1;
}

void LabelGizmo::begin(Node &node, int)
{
    if (const Label *label = node.as<Label>())
    {
        active_ = &node;
        start_ = label->width;
    }
}

void LabelGizmo::drag(Node &node, int, CanvasPoint world, int grid)
{
    Label *label = node.as<Label>();
    WrapBox b;
    if (!label || &node != active_ || !wrapBox(node, b))
        return;
    const float x = float(canvas_snap::toGrid(world.x, grid));
    label->width = std::clamp(int(canvas_snap::toPixel(float(b.side * b.perPixel) * (x - b.x))), 0, b.widest);
}

OrderedJson LabelGizmo::finish(Node &node, std::string &label, std::string &)
{
    OrderedJson values = OrderedJson::object();
    const Label *text = node.as<Label>();
    if (!text || &node != active_)
        return values;
    active_ = nullptr;
    if (text->width != start_)
        values["width"] = text->width;
    label = "Set the width of " + std::string(text->name());
    return values;
}

void LabelGizmo::cancel(Node &node)
{
    if (Label *label = node.as<Label>(); label && &node == active_)
        label->width = start_;
    active_ = nullptr;
}
