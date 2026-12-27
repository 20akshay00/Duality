// Viewport3D: the canvas's 3D view (3D-12, docs/learning/3d.html section 5k): the scene's 3D nodes seen
// from the editor's own camera (orbit_camera.h), drawn by the DS's 3D engines at the view's size
// (view_3d_renderer.h), with the editor's lines over and under it.
//
//   in the picture      a grid on the ground (1 m, or 10 m from far away), fading with distance, and
//                       the axes through the origin (x red, y green, z blue): drawn by the renderer
//                       behind what is nearer (its depth buffer), so the scene hides them properly;
//                       every collision shape's lines (collision_shape_lines.h)
//   over it             the selection's meshes outlined; a marker for each 3D node without a mesh
//                       (cameras, lights, pivots) that a click selects; the selected camera's view
//                       (its frustum to 3 m) and the selected light's direction; an axis compass in
//                       the corner (click a dot: look along that axis)
//   top-left corner     the view menu (named views, orthogonal, frame, reset) and the Camera
//                       toggle: the DS's own picture instead, the main screen as the scene's
//                       current Camera3D sees it, 256 x 192 at a whole scale
//
// At most PIXEL_BUDGET pixels are drawn: a bigger canvas (a high-DPI screen) gets a half- or
// third-size picture, enlarged pixel for pixel (the CPU draws it; its cost grows with the pixels).
//
// Navigation is Godot's (orbit_camera.h). A click picks the mesh under the cursor (the pixel's
// owner) or a marker; CanvasPanel turns it into a selection (instances select as a whole).
//
// A selected NavigationRegion3D shows its cells and gets its bar, brush and path preview
// (navigation_region_tool.h, G12b).
//
// With the Move, Rotate or Scale tool the selected 3D node gets its handles (transform_gizmo_3d.h,
// 3D-13): a drag changes the preview's live node as the mouse moves and, when it ends, hands back
// the scene file's values for one undoable step. A click on a handle never picks. The other
// selected nodes follow the drag (TransformGizmo3D::follow).
//
// A drag from empty space with the Select tool, or with Shift, draws a box: it picks what shows inside
// it (the meshes that drew its pixels, and markers), so what is hidden behind them isn't picked.

#pragma once

#include "editor/canvas/view_2d/canvas_view.h" // CanvasPoint
#include "editor/canvas/view_3d/navigation_region_tool.h"
#include "editor/canvas/view_3d/path_tool_3d.h"
#include "editor/canvas/view_3d/orbit_camera.h"
#include "editor/canvas/view_3d/transform_gizmo_3d.h"
#include "editor/canvas/view_3d/view_3d_renderer.h"

#include <optional>
#include <string>
#include <vector>

class CanvasTextures;
class Node;
class Node3D;
class PreviewScene;
class ScreensPicture;

// The canvas's tool as the 3D view uses it.
struct View3DTools
{
    bool gizmo = false;      // a transform tool is chosen (not Select)
    Gizmo3DTool tool = Gizmo3DTool::Move;
    bool localAxes = false;  // move and rotate along the node's own axes
    Snap3D snap;             // Ctrl while dragging already applied
    bool editable = false;   // the selection may be changed (not locked)
    std::vector<const Node *> alsoSelected; // the selected nodes besides the main one: outlined
    std::vector<Node3D *> followers;        // those of them the handles take along
};

// What a frame of the 3D view did.
struct View3DResult
{
    std::optional<Node *> picked; // a click: the node picked (nullptr: empty space)
    std::optional<std::vector<Node *>> boxed; // a box was drawn: what shows in it
    bool adds = false; // Shift: the picked or boxed nodes go in or out of the selection
    // A handle's drag ended: the scene file's values that changed (empty: none) and the step's name.
    bool gizmoFinished = false;
    OrderedJson changes;
    std::string label;
    std::vector<OrderedJson> followerChanges; // the same for each of View3DTools::followers
};

class Viewport3D
{
public:
    // Draws the view in the canvas rectangle and handles its navigation and the selection's handles
    // (the canvas's invisible button is the last item). `throughCamera` is the view menu's Camera toggle.
    View3DResult draw(OrbitCamera &camera, bool &throughCamera, PreviewScene &preview, Node *selected,
                      const View3DTools &tools, CanvasTextures &textures, ScreensPicture &screens, CanvasPoint origin,
                      CanvasPoint size);
    // Where something dropped at `mouse` lands, in the world: on the surface drawn there, else on the
    // ground (y = 0) in front, else 5 m ahead; x and z snapped to the step when `snap.on`.
    Vec3f dropPoint(const OrbitCamera &camera, CanvasPoint origin, CanvasPoint size, CanvasPoint mouse,
                    const Snap3D &snap) const;
    bool dragging() const { return gizmo_.dragging() || boxing_; }
    void cancelDrag(PreviewScene &preview); // the nodes back as they were
    // The position (as the file writes it) of `node` moved by `step` metres in the world.
    static OrderedJson movedPosition(const Node3D &node, Vec3f step);
    // Shows `node` (and what is under it) whole; the whole scene for nullptr.
    static void frame(OrbitCamera &camera, const PreviewScene &preview, const Node *node);
    // The view a scene opens with: from the front right, the whole scene framed.
    static void resetView(OrbitCamera &camera, const PreviewScene &preview);
    // The numpad's views (canvas focused): 1 / 3 / 7, Ctrl for the opposite, 5 orthogonal; Home resets.
    static void handleViewKeys(OrbitCamera &camera, const PreviewScene &preview);
    // While the right button flies the camera, W A S D Q E are the flight's, not the tools'.
    bool flying() const { return flying_; }
    // For the status line.
    std::string status(const OrbitCamera &camera, bool throughCamera) const;

private:
    void navigate(OrbitCamera &camera, CanvasPoint size);
    // The view menu and the Camera toggle, in the view's top-left corner.
    void drawViewMenu(OrbitCamera &camera, bool &throughCamera, const PreviewScene &preview, const Node *selected,
                      CanvasPoint origin);
    // The axis compass; the view a click on its dot under `mouse` would choose.
    std::optional<OrbitView> drawCompass(const OrbitCamera &camera, CanvasPoint origin, CanvasPoint size,
                                         CanvasPoint mouse);
    // Markers for 3D nodes without a mesh; the one under `mouse` (within a few pixels) in `under`.
    // `boxed`: takes those inside the box (nullptr: no box to fill).
    void drawMarkers(const OrbitCamera &camera, const Node &root, const std::vector<const Node *> &selected,
                     CanvasPoint origin, CanvasPoint size, CanvasPoint mouse, Node *&under, float &underDistance,
                     std::vector<Node *> *boxed);
    // The box from boxFrom_ to `mouse` on the screen, its corners sorted.
    void boxCorners(CanvasPoint mouse, CanvasPoint origin, CanvasPoint &mn, CanvasPoint &mx) const;
    void drawSelectedGizmo(const OrbitCamera &camera, const Node &selected, CanvasPoint origin, CanvasPoint size,
                           bool withAxes);
    View3DResult drawFreeView(OrbitCamera &camera, PreviewScene &preview, Node *selected, const View3DTools &tools,
                              CanvasTextures &textures, CanvasPoint origin, CanvasPoint size);
    // The transform handles: drawn, hovered, dragged. True while the mouse is theirs (no picking).
    bool handleGizmo(const OrbitCamera &camera, PreviewScene &preview, Node3D &node, const View3DTools &tools,
                     CanvasPoint origin, CanvasPoint size, View3DResult &result);
    void drawGizmoShapes(const std::vector<GizmoShape> &shapes, CanvasPoint origin, Gizmo3DHandle lit) const;
    std::optional<Node *> drawThroughCamera(PreviewScene &preview, CanvasTextures &textures, ScreensPicture &screens,
                                            CanvasPoint origin, CanvasPoint size);

    View3DRenderer renderer_;
    // What the free view's last picture was made from. While all of it stays the same the picture
    // does too, and a frame skips making the list and the lines (PreviewScene::changes counts every
    // change to the preview's nodes).
    struct DrawnFrom
    {
        const Node *root = nullptr;
        uint64_t changes = 0;
        const Node *selected = nullptr;
        std::vector<const Node *> alsoSelected;
        int width = 0, height = 0;
        const uint8_t *textures = nullptr;
        renderer_3d::ViewPoint view;
        bool sameAs(const DrawnFrom &o) const;
    };
    std::optional<DrawnFrom> drawnFrom_;
    bool flying_ = false;
    bool cameraOverride_ = false; // "through camera" without a camera in the scene
    float renderMillis_ = 0;      // the last redraw's time
    bool panningWithSpace_ = false;
    // The free view draws at most this many pixels (about 1600 x 940): a bigger canvas is drawn at a
    // half, a third, ... of its size, enlarged.
    static constexpr int64_t PIXEL_BUDGET = 1500000;
    int scale_ = 1;

    NavigationRegionTool navigation_;
    PathTool3D paths_;
    TransformGizmo3D gizmo_;
    Node3D *gizmoNode_ = nullptr; // the node being dragged (the preview's)
    Transform3DValues gizmoValues_; // its values now
    CanvasPoint gizmoFrom_;         // where the mouse went down
    bool gizmoMoved_ = false;       // gone far enough to count as a drag
    struct Follower
    {
        Node3D *node; // the preview's
        Affine3f parent;
        Transform3DValues start;
    };
    std::vector<Follower> followers_; // taken along by the drag
    bool boxing_ = false, boxAdds_ = false;
    CanvasPoint boxFrom_; // from the view's corner
};
