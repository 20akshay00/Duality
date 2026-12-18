// PathTool3D: the 3D view's Path3D curves and the selected path's handles (docs/game-features-plan.md,
// F4), the 3D twin of the 2D canvas's PathGizmo (view_2d/gizmos/path_gizmo.h).
//
//   lines     every visible Path3D's curve, from the engine's own samples (the curve the game
//             follows), faint, the selected one bright
//   handles   the selected path's points (squares) and pulled-out handles (small squares, a line to
//             their point), drawn over the picture
//   drag      a point or a handle moves in the plane facing the camera through where it was (the
//             mouse gives two coordinates; turn the view to move along the third); a point takes its
//             handles with it. Shift+drag on a point pulls out its handles, mirrored; Shift while
//             dragging a handle mirrors it into the opposite one
//   Ctrl+click   adds a point at the end, on the surface under the mouse (or the ground)
//   right-click  on a point removes it, on a handle sets it back to zero
//
// A drag changes the preview's live node as the mouse moves; when it ends, `changes` holds the three
// properties as the scene file writes them, for one undoable step.

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h" // OrderedJson
#include "editor/canvas/view_2d/canvas_view.h"        // CanvasPoint
#include "editor/canvas/view_3d/orbit_camera.h"
#include "editor/canvas/view_3d/view_3d_renderer.h"

#include <functional>
#include <string>
#include <vector>

class Node;
class Path3D;

class PathTool3D
{
public:
    // Every visible Path3D's curve under `root`, in view pixels of a `width` x `height` view.
    static void addLines(const Node &root, const Node *selected, const OrbitCamera &camera, float width,
                         float height, std::vector<ViewLine> &out);

    // The selected path's handles, drawn over the canvas at `origin` (`size` canvas pixels), and the
    // mouse on them (only when `editable`). `dropAt` gives the world point on the surface under a
    // canvas point. True while the mouse is the tool's (the view doesn't pick, the transform gizmo
    // doesn't take it). A finished edit fills `changes` and `label`.
    bool handleMouse(Path3D &path, const OrbitCamera &camera, CanvasPoint origin, CanvasPoint size, bool hovered,
                     bool editable, const std::function<Vec3f(CanvasPoint)> &dropAt, OrderedJson &changes,
                     std::string &label);

private:
    struct Snapshot
    {
        std::vector<Vec3f> points, ins, outs; // the path's space
    };
    const Path3D *active_ = nullptr; // the path being dragged
    int handle_ = -1;                // 3i point i, 3i + 1 its in handle, 3i + 2 its out handle
    bool mirror_ = false;
    Snapshot start_;
    Vec3f planePoint_, planeNormal_; // the drag's plane, world
};
