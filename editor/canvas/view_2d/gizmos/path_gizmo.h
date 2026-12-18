// PathGizmo: a Path2D's curve, drawn from the engine's own samples (so the editor shows the curve the
// game follows), with handles on the points and their Bezier handles (docs/game-features-plan.md, F4).
//
// Handles are numbered three per point: 3i the point, 3i + 1 its in handle, 3i + 2 its out handle.
// Dragging a point moves it with its handles; dragging a handle moves only that handle. Shift+drag on
// a point pulls out both of its handles, mirrored (a smooth curve through the point). Ctrl+click adds a
// point at the end; a right-click on a point removes it, on a handle sets it back to zero. Shift while
// dragging a handle mirrors it into the opposite one.

#pragma once

#include "editor/canvas/view_2d/gizmos/gizmo.h"

#include <vector>

class PathGizmo : public Gizmo
{
public:
    void draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const override;
    bool contains(const Node &node, CanvasPoint world) const override;
    bool bounds(const Node &node, CanvasPoint &min, CanvasPoint &max) const override;
    int handleAt(const GizmoCanvas &canvas, const Node &node, CanvasPoint mouse) const override;
    void begin(Node &node, int handle) override;
    void drag(Node &node, int handle, CanvasPoint world, int grid) override;
    OrderedJson finish(Node &node, std::string &label, std::string &problem) override;
    void cancel(Node &node) override;
    GizmoEdit addAt(const Node &node, CanvasPoint world) const override;
    GizmoEdit removeHandle(const Node &node, int handle) const override;

    // Handle numbers (see above).
    static int pointHandle(int point) { return 3 * point; }
    static int inHandle(int point) { return 3 * point + 1; }
    static int outHandle(int point) { return 3 * point + 2; }

private:
    struct Snapshot
    {
        std::vector<CanvasPoint> points, ins, outs; // node space
    };
    const Node *active_ = nullptr;
    Snapshot start_;
    bool mirror_ = false; // Shift held when the drag began: a handle drag also sets the opposite one
};
