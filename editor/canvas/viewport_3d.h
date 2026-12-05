// Viewport3D: the canvas's 3D view (3D-12, docs/3d.html section 5k): the scene's 3D nodes seen
// from the editor's own camera (orbit_camera.h), drawn by the DS's 3D engines at the view's size
// (view_3d_renderer.h), with the editor's lines over and under it.
//
//   in the picture      a grid on the ground (1 m, or 10 m from far away), fading with distance, and
//                       the axes through the origin (x red, y green, z blue): drawn by the renderer
//                       behind what is nearer (its depth buffer), so the scene hides them properly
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

#pragma once

#include "editor/canvas/canvas_view.h" // CanvasPoint
#include "editor/canvas/orbit_camera.h"
#include "editor/canvas/view_3d_renderer.h"

#include <optional>
#include <string>
#include <vector>

class CanvasTextures;
class Node;
class PreviewScene;

class Viewport3D
{
public:
    // Draws the view in the canvas rectangle and handles its navigation (the canvas's invisible
    // button is the last item). A click: the node picked (nullptr: empty space); nullopt: no click.
    // `throughCamera` is the view menu's Camera toggle.
    std::optional<Node *> draw(OrbitCamera &camera, bool &throughCamera, PreviewScene &preview,
                               const Node *selected, CanvasTextures &textures, CanvasPoint origin, CanvasPoint size);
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
    void drawMarkers(const OrbitCamera &camera, const Node &root, const Node *selected, CanvasPoint origin,
                     CanvasPoint size, CanvasPoint mouse, Node *&under, float &underDistance);
    void drawSelectedGizmo(const OrbitCamera &camera, const Node &selected, CanvasPoint origin, CanvasPoint size);
    std::optional<Node *> drawFreeView(OrbitCamera &camera, PreviewScene &preview, const Node *selected,
                                       CanvasTextures &textures, CanvasPoint origin, CanvasPoint size);
    std::optional<Node *> drawThroughCamera(PreviewScene &preview, CanvasTextures &textures, CanvasPoint origin,
                                            CanvasPoint size);

    View3DRenderer renderer_;
    bool flying_ = false;
    bool cameraOverride_ = false; // "through camera" without a camera in the scene
    float renderMillis_ = 0;      // the last redraw's time
    bool panningWithSpace_ = false;
    // The free view draws at most this many pixels (about 1600 x 940): a bigger canvas is drawn at a
    // half, a third, ... of its size, enlarged.
    static constexpr int64_t PIXEL_BUDGET = 1500000;
    int scale_ = 1;
};
