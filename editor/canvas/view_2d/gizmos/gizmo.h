// Gizmo: what the canvas draws for a node type beyond its image, and the handles that
// edit it (docs/editor-plan.md, section 5.6). Drawn in the world view only, never in the
// game. One gizmo per engine type that needs one (gizmo_set.h picks it by the node's
// type, falling back along its bases; a game type gets its engine base's).
//
// Every node with a gizmo has it drawn (faint); the selected node's is bright, with its
// handles. A handle drag changes the preview's live node while the mouse moves; when it
// ends, finish() gives the values to write, as the scene file says them, for one
// SetPropertiesCommand (a node inside an instance gets them as an override).
//
// Handles are numbered by the gizmo; -1 is none. Coordinates: `world` points are world
// pixels; `mouse` is the screen position.

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h"
#include "editor/canvas/view_2d/canvas_items.h"
#include "editor/canvas/view_2d/canvas_view.h"

#include "imgui.h"

#include <string>

class Node;

// Where the gizmo draws: the canvas's draw list, view and origin.
struct GizmoCanvas
{
    ImDrawList *draw = nullptr;
    const CanvasView *view = nullptr;
    CanvasPoint origin;

    CanvasPoint screen(CanvasPoint world) const { return view->toScreen(world, origin); }
    CanvasPoint world(CanvasPoint screen) const { return view->toWorld(screen, origin); }
    float zoom() const { return view->zoom(); }
};

// What a click did to a node (a point added or removed), or why it couldn't.
struct GizmoEdit
{
    bool handled = false;  // the click was the gizmo's (not a selection)
    OrderedJson values;    // to write; empty: nothing
    std::string label;     // the undo step's name
    std::string problem;   // why nothing was written ("" if it was)
};

class Gizmo
{
public:
    virtual ~Gizmo() = default;

    virtual void draw(const GizmoCanvas &canvas, const Node &node, bool selected, int hoveredHandle) const = 0;
    // Does world point `world` hit the node? For nodes the canvas draws no image for (a body
    // with only a shape), so a click can select them.
    virtual bool contains(const Node &, CanvasPoint) const { return false; }
    // The world rectangle it covers, for framing (F) a node with no image; false if none.
    virtual bool bounds(const Node &, CanvasPoint &, CanvasPoint &) const { return false; }

    // The selected node's handle under the mouse, or -1.
    virtual int handleAt(const GizmoCanvas &, const Node &, CanvasPoint) const { return -1; }
    virtual void begin(Node &, int) {}
    // `grid`: snap to multiples of it (0: whole pixels).
    virtual void drag(Node &, int, CanvasPoint, int) {}
    // The drag is over: the values to write ({} if none), or a problem.
    virtual OrderedJson finish(Node &, std::string &label, std::string &problem)
    {
        (void)label, (void)problem;
        return {};
    }
    virtual void cancel(Node &) {}

    // A click on the selected node with a modifier: Ctrl+click (`add`) or a right-click on
    // handle `handle` (remove).
    virtual GizmoEdit addAt(const Node &, CanvasPoint) const { return {}; }
    virtual GizmoEdit removeHandle(const Node &, int) const { return {}; }
};

namespace gizmo_style {

constexpr ImU32 SHAPE = IM_COL32(64, 224, 112, 255);      // collision shapes (the PC host's F2 green)
constexpr ImU32 SHAPE_FILL = IM_COL32(64, 224, 112, 28);
constexpr ImU32 INVALID = IM_COL32(255, 80, 80, 255);     // a polygon the engine would refuse
constexpr ImU32 RAY = IM_COL32(255, 200, 64, 255);        // RayCast2D
constexpr ImU32 LIMITS = IM_COL32(255, 200, 64, 255);     // Camera2D limits
constexpr ImU32 PATH = IM_COL32(96, 160, 255, 255);       // Path2D curves
constexpr ImU32 PARTICLES = IM_COL32(255, 140, 200, 255); // Particles2D emission
constexpr ImU32 SOUND = IM_COL32(185, 156, 255, 255);     // AudioStreamPlayer2D range
constexpr ImU32 HANDLE = IM_COL32(255, 255, 255, 255);
constexpr ImU32 HANDLE_HOVERED = IM_COL32(255, 105, 180, 255);
constexpr float HANDLE_SIZE = 5.0f; // half a square handle, screen pixels

// A square handle at a screen point, and whether `mouse` is on it.
void drawHandle(ImDrawList *draw, CanvasPoint at, bool hovered, bool small = false);
bool onHandle(CanvasPoint at, CanvasPoint mouse);
// Dimmed colour for an unselected node's gizmo.
ImU32 faint(ImU32 colour);

} // namespace gizmo_style
