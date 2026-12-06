// TransformTool: the canvas's select / move / rotate / scale tools (docs/editor-plan.md,
// section 5.6) and their handles on the selected node.
//
//   Select (Q)  click to select; drag a selected node to move it
//   Move (W)    arrows along x and y (drag one to move along it only)
//   Rotate (E)  a ring: drag around it; whole degrees, 15 degree steps with Shift
//   Scale (R)   squares on the node's own x and y axes, and one for both
//
// While dragging, the tool changes the preview's live node (so the canvas follows the
// mouse without rebuilding the scene); when the drag ends it hands back the values to
// write, as the scene file says them, for one SetPropertiesCommand: snapped engine
// values (section 7.4): positions in whole pixels (on the grid when snapping), angles in
// degrees, scales rounded to fx12.

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h"
#include "duality/core/math/linalg/vector2.h"
#include "editor/canvas/view_2d/canvas_items.h"

#include "imgui.h"

#include <string>

class Node2D;

enum class CanvasTool
{
    Select,
    Move,
    Rotate,
    Scale,
};

enum class TransformHandle
{
    None,
    Body, // the node itself: a free move
    MoveX,
    MoveY,
    Rotate,
    ScaleX,
    ScaleY,
    ScaleBoth,
};

class TransformTool
{
public:
    CanvasTool tool = CanvasTool::Select;

    // Handles are drawn and hit in screen pixels around the node's origin.
    TransformHandle handleAt(const Node2D &node, const CanvasView &view, CanvasPoint canvasOrigin,
                             CanvasPoint mouse) const;
    void drawHandles(ImDrawList *draw, const Node2D &node, const CanvasView &view, CanvasPoint canvasOrigin,
                     TransformHandle hovered) const;

    void begin(Node2D &node, TransformHandle handle, CanvasPoint mouseWorld);
    // `snapGrid`: positions to multiples of it (0: whole pixels only); `fineAngle` false:
    // 15 degree steps.
    void drag(CanvasPoint mouseWorld, int snapGrid, bool angleSteps);
    bool dragging() const { return node_ != nullptr; }
    Node2D *node() const { return node_; }
    // The drag is over: the values to write ({} if nothing changed) and the step's name.
    OrderedJson finish(std::string &label);
    void cancel(); // puts the node back as it was

    // A nudge by (dx, dy) world pixels (arrow keys): the new position, as the file says it.
    static OrderedJson nudge(const Node2D &node, int dx, int dy);

    // The file's form of an engine value.
    static OrderedJson positionValue(Vector2 position);
    static OrderedJson rotationValue(int binaryRadians);
    static OrderedJson scaleValue(Vector2 scale);

private:
    Node2D *node_ = nullptr;
    TransformHandle handle_ = TransformHandle::None;
    CanvasPoint startMouse_, startGlobal_;
    Vector2 startPosition_, startScale_;
    int startRotation_ = 0;
    CanvasTransform parent_; // the parent's global transform at the start
    CanvasTransform global_; // the node's
};
