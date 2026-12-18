// NavigationRegionGizmo: a selected NavigationRegion2D's blocked cells, tinted, and a path
// preview (G12a): Ctrl+click places the start, Ctrl+click again the goal (then they alternate);
// both are handles to drag. The preview runs the engine's own search and string pulling on
// the region's grid and draws the cells found, the corner points kept and the expansions.
// The points are the editor's only: nothing is written to the scene.

#pragma once

#include "duality/core/navigation/search_memory.h"
#include "editor/canvas/view_2d/gizmos/gizmo.h"

#include <memory>
#include <vector>

class NavigationRegion2D;

class NavigationRegionGizmo : public Gizmo
{
public:
    void draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const override;
    int handleAt(const GizmoCanvas &canvas, const Node &node, CanvasPoint mouse) const override;
    void begin(Node &, int handle) override { dragging_ = handle; }
    void drag(Node &, int, CanvasPoint world, int) override;
    void cancel(Node &) override { dragging_ = -1; }
    OrderedJson finish(Node &, std::string &, std::string &) override
    {
        dragging_ = -1;
        return {};
    }
    GizmoEdit addAt(const Node &node, CanvasPoint world) const override;

private:
    void drawPath(const GizmoCanvas &canvas, NavigationRegion2D &region) const;

    mutable CanvasPoint ends_[2];
    mutable int endsPlaced_ = 0; // 0, 1 or 2; the next Ctrl+click moves end endsPlaced_ % 2
    mutable const Node *for_ = nullptr; // the region the points belong to
    int dragging_ = -1;
    mutable std::vector<SearchNode> nodes_;
    mutable std::vector<OpenEntry> open_;
    mutable std::unique_ptr<SearchMemory> memory_;
};
