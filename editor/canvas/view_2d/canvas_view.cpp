#include "editor/canvas/view_2d/canvas_view.h"

#include <algorithm>
#include <cmath>

CanvasPoint CanvasView::toScreen(CanvasPoint w, CanvasPoint o) const
{
    return {o.x + (w.x - topLeft_.x) * zoom_, o.y + (w.y - topLeft_.y) * zoom_};
}

CanvasPoint CanvasView::toWorld(CanvasPoint s, CanvasPoint o) const
{
    return {topLeft_.x + (s.x - o.x) / zoom_, topLeft_.y + (s.y - o.y) / zoom_};
}

void CanvasView::zoomAt(CanvasPoint screen, CanvasPoint origin, float factor)
{
    const CanvasPoint fixed = toWorld(screen, origin);
    zoom_ = std::clamp(zoom_ * factor, MIN_ZOOM, MAX_ZOOM);
    // The fixed world point stays under the cursor: topLeft = fixed - (screen - origin) / zoom.
    topLeft_ = {fixed.x - (screen.x - origin.x) / zoom_, fixed.y - (screen.y - origin.y) / zoom_};
}

void CanvasView::pan(float dx, float dy)
{
    topLeft_.x -= dx / zoom_;
    topLeft_.y -= dy / zoom_;
}

void CanvasView::frame(float x0, float y0, float x1, float y1, float canvasWidth, float canvasHeight)
{
    const float w = std::max(x1 - x0, 1.0f), h = std::max(y1 - y0, 1.0f);
    const float fit = std::min(canvasWidth / w, canvasHeight / h);
    float z = MIN_ZOOM;
    while (z * 2 <= fit && z * 2 <= MAX_ZOOM)
        z *= 2;
    zoom_ = z;
    topLeft_ = {(x0 + x1) / 2 - canvasWidth / 2 / zoom_, (y0 + y1) / 2 - canvasHeight / 2 / zoom_};
    framed = true;
}

namespace canvas_snap {

int toPixel(float v) { return int(std::lround(v)); }

int toGrid(float v, int grid)
{
    if (grid <= 1)
        return toPixel(v);
    return int(std::lround(v / float(grid))) * grid;
}

float angleStep(float degrees, float step) { return step > 0 ? std::round(degrees / step) * step : degrees; }

float normaliseDegrees(float d)
{
    d = std::fmod(d, 360.0f);
    if (d > 180.0f)
        d -= 360.0f;
    if (d <= -180.0f)
        d += 360.0f;
    return d;
}

double scaleValue(float factor)
{
    const double fx12 = std::round(double(factor) * 4096.0) / 4096.0;
    return std::round(fx12 * 1000.0) / 1000.0;
}

} // namespace canvas_snap
