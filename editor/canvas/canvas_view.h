// CanvasView: where the world view looks (docs/editor-plan.md, section 5.6): which
// world pixel is at the canvas's top-left corner, and how many screen pixels a world
// pixel takes (the zoom). Plus the snapping rules for values the canvas writes. Plain
// maths, no ImGui: tested in tests/editor/canvas/.
//
// The editor works in floats here (screen positions, zoom); the values it writes into
// the scene are snapped engine values (section 7.4): whole pixels for positions, so
// what the editor saves is exactly what the DS shows.

#pragma once

struct CanvasPoint
{
    float x = 0, y = 0;
};

class CanvasView
{
public:
    static constexpr float MIN_ZOOM = 0.125f, MAX_ZOOM = 32.0f;

    // `canvasOrigin`: the canvas's top-left corner on screen.
    CanvasPoint toScreen(CanvasPoint world, CanvasPoint canvasOrigin) const;
    CanvasPoint toWorld(CanvasPoint screen, CanvasPoint canvasOrigin) const;

    // Zoom by `factor`, keeping the world point under `screen` where it is.
    void zoomAt(CanvasPoint screen, CanvasPoint canvasOrigin, float factor);
    void pan(float dx, float dy); // screen pixels
    // Show the world rectangle [x0, x1] x [y0, y1] whole and centred in a canvas of
    // that size, at a zoom that is a power of two (pixel art stays crisp).
    void frame(float x0, float y0, float x1, float y1, float canvasWidth, float canvasHeight);

    float zoom() const { return zoom_; }
    CanvasPoint topLeft() const { return topLeft_; }
    bool framed = false; // set once the view has been framed for its scene

private:
    CanvasPoint topLeft_; // world point at the canvas's top-left corner
    float zoom_ = 2.0f;
};

namespace canvas_snap {

int toPixel(float v);                // nearest whole pixel
int toGrid(float v, int grid);       // nearest multiple of `grid` (grid <= 1: nearest pixel)
float angleStep(float degrees, float step); // nearest multiple of `step`
// Degrees in (-180, 180]: how the canvas writes rotations.
float normaliseDegrees(float degrees);
// A scale factor as the file says it: rounded to 1/4096 (fx12) and to three decimals, the
// coarser, so dragging writes 1.25 rather than 1.2497559.
double scaleValue(float factor);

} // namespace canvas_snap
