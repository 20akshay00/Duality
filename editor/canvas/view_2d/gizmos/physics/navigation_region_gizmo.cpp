#include "editor/canvas/view_2d/gizmos/physics/navigation_region_gizmo.h"

#include "duality/core/navigation/path_points.h"
#include "duality/nodes/2d/navigation/navigation_region2d.h"

#include <cstdio>

namespace {

constexpr ImU32 BLOCKED = IM_COL32(255, 80, 80, 60);
constexpr ImU32 CELLS = IM_COL32(255, 200, 64, 160);  // the search's cells
constexpr ImU32 PULLED = IM_COL32(64, 224, 112, 255); // the kept corner points

CanvasPoint centre(const NavigationRegion2D &r, const CanvasTransform &t, int cell)
{
    const float s = float(r.cellSize());
    return {t.x + (float(r.grid().nodeX(cell)) + 0.5f) * s, t.y + (float(r.grid().nodeY(cell)) + 0.5f) * s};
}

// The region's grid is built on first use: drawing a selected region may build it.
NavigationRegion2D *usable(const Node &node)
{
    auto *r = const_cast<NavigationRegion2D *>(node.as<NavigationRegion2D>());
    return r && r->tileMap && r->hasGrid() ? r : nullptr;
}

} // namespace

void NavigationRegionGizmo::draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const
{
    NavigationRegion2D *r = selected ? usable(node) : nullptr;
    if (!r)
        return;
    if (for_ != &node)
        for_ = &node, endsPlaced_ = 0;
    const CanvasTransform t = CanvasTransform::of(*r->tileMap);
    const NavigationGrid &g = r->grid();
    const float s = float(r->cellSize());
    for (int y = 0; y < g.height(); ++y)
        for (int x = 0; x < g.width(); ++x)
            if (g.blocked(x, y))
            {
                const CanvasPoint a = canvas.screen({t.x + float(x) * s, t.y + float(y) * s});
                const CanvasPoint b = canvas.screen({t.x + float(x + 1) * s, t.y + float(y + 1) * s});
                canvas.draw->AddRectFilled({a.x, a.y}, {b.x, b.y}, BLOCKED);
            }
    if (endsPlaced_ == 2)
        drawPath(canvas, *r);
    for (int i = 0; i < endsPlaced_; ++i)
        gizmo_style::drawHandle(canvas.draw, canvas.screen(ends_[i]), hoveredHandle == i);
}

void NavigationRegionGizmo::drawPath(const GizmoCanvas &canvas, NavigationRegion2D &r) const
{
    const NavigationGrid &g = r.grid();
    if (int(nodes_.size()) < g.nodeCount())
    {
        nodes_.assign(size_t(g.nodeCount()), SearchNode{});
        open_.assign(size_t(g.nodeCount()), OpenEntry{});
        memory_ = std::make_unique<SearchMemory>(nodes_.data(), open_.data(), g.nodeCount());
    }
    const CanvasTransform t = CanvasTransform::of(*r.tileMap);
    auto cellOf = [&](CanvasPoint p) {
        // cellAt clamps to the grid; it measures from the map's corner as the engine does.
        return r.cellAt({fx12::fromRaw(int32_t(p.x * 4096.0f)), fx12::fromRaw(int32_t(p.y * 4096.0f))});
    };
    const int start = g.nearestOpen(cellOf(ends_[0]), NavigationQueue<NavigationGrid>::SNAP_RADIUS);
    const int goal = g.nearestOpen(cellOf(ends_[1]), NavigationQueue<NavigationGrid>::SNAP_RADIUS);
    char text[64];
    const CanvasPoint label = canvas.screen(ends_[1]);
    if (start < 0 || goal < 0)
    {
        canvas.draw->AddText({label.x + 8, label.y - 8}, gizmo_style::INVALID, "no open cell near");
        return;
    }
    PathSearch<NavigationGrid> search(g, *memory_);
    search.begin(start, goal);
    search.step(1 << 30);
    if (search.status() != SearchStatus::Found)
    {
        std::snprintf(text, sizeof text, "no path (%d expansions)", search.expansions());
        canvas.draw->AddText({label.x + 8, label.y - 8}, gizmo_style::INVALID, text);
        return;
    }
    for (int at = goal; at != start; at = search.from(at))
    {
        const CanvasPoint a = canvas.screen(centre(r, t, at)), b = canvas.screen(centre(r, t, search.from(at)));
        canvas.draw->AddLine({a.x, a.y}, {b.x, b.y}, CELLS, 1.0f);
        canvas.draw->AddCircleFilled({a.x, a.y}, 2.0f, CELLS);
    }
    PathPoints points;
    StringPull<NavigationGrid> pull;
    pull.begin(g, search, points);
    int spent = 0;
    pull.step(1 << 30, spent);
    CanvasPoint from = canvas.screen(centre(r, t, start));
    for (int i = 0; i < points.count; ++i)
    {
        const CanvasPoint to = canvas.screen(centre(r, t, points.nodes[i]));
        canvas.draw->AddLine({from.x, from.y}, {to.x, to.y}, PULLED, 2.0f);
        canvas.draw->AddCircleFilled({to.x, to.y}, 4.0f, PULLED);
        from = to;
    }
    std::snprintf(text, sizeof text, "%d expansions, %d points%s", search.expansions(), points.count,
                  points.truncated ? " (truncated)" : "");
    canvas.draw->AddText({label.x + 8, label.y - 8}, PULLED, text);
}

int NavigationRegionGizmo::handleAt(const GizmoCanvas &canvas, const Node &node, CanvasPoint mouse) const
{
    if (for_ != &node)
        return -1;
    for (int i = 0; i < endsPlaced_; ++i)
        if (gizmo_style::onHandle(canvas.screen(ends_[i]), mouse))
            return i;
    return -1;
}

void NavigationRegionGizmo::drag(Node &, int, CanvasPoint world, int)
{
    if (dragging_ >= 0 && dragging_ < endsPlaced_)
        ends_[dragging_] = world;
}

GizmoEdit NavigationRegionGizmo::addAt(const Node &node, CanvasPoint world) const
{
    GizmoEdit edit;
    if (!usable(node))
        return edit;
    if (for_ != &node)
        for_ = &node, endsPlaced_ = 0;
    if (endsPlaced_ < 2)
        ends_[endsPlaced_++] = world;
    else
    {
        ends_[0] = ends_[1]; // the old goal becomes the start: a chain of previews
        ends_[1] = world;
    }
    edit.handled = true;
    return edit;
}
