// ParticlesGizmo: a Particles2D's emission area (its rectangle or circle) and the directions particles
// fly at birth (an arrow along `direction`, two lines at its `spread`), all in the node's space. Handles:
// the arrow's tip turns `direction` (whole degrees); a corner sizes the rectangle, a point on the circle
// its radius.

#pragma once

#include "editor/canvas/view_2d/gizmos/gizmo.h"

class ParticlesGizmo : public Gizmo
{
public:
    void draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const override;
    int handleAt(const GizmoCanvas &canvas, const Node &node, CanvasPoint mouse) const override;
    void begin(Node &node, int handle) override;
    void drag(Node &node, int handle, CanvasPoint world, int grid) override;
    OrderedJson finish(Node &node, std::string &label, std::string &problem) override;
    void cancel(Node &node) override;

private:
    const Node *active_ = nullptr;
    int handle_ = -1;
    int startDirection_ = 0;
    CanvasPoint startRect_;
    float startRadius_ = 0;
};
