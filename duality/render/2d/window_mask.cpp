#include "duality/render/2d/window_mask.h"

#include "duality/core/math/geometry/geometry.h"

#include <algorithm>

namespace {

constexpr int W = 256;
using window_mask::CLOSED;
const uint32_t FULL_LINE = maskSpan(0, 128) | uint32_t(maskSpan(128, 256)) << 16; // 256 pixels: both windows

// Mask x < edge (from the left) or x >= edge (from the right) on one line.
uint32_t horizontalRun(int edge, bool fromLeft)
{
    edge = std::clamp(edge, 0, W);
    if (fromLeft ? edge >= W : edge <= 0)
        return FULL_LINE;
    return fromLeft ? maskSpan(0, edge) : maskSpan(edge, W);
}

} // namespace

namespace window_mask {

void iris(int centreX, int centreY, int closed, Engine screen, const ScreenLayout &layout, WindowMask &out)
{
    const int top = layout.worldTop[int(screen)], lines = layout.height;
    const int worldBottom = layout.worldTop[ENGINE_COUNT - 1] + layout.height;
    // The radius shrinks linearly from the farthest corner of either screen to 0.
    const int64_t rMax = farthestCorner(centreX, centreY, 0, layout.worldTop[0], W, worldBottom);
    const int64_t r = rMax * (CLOSED - closed) / CLOSED;
    for (int y = 0; y < lines; y++)
    {
        // Inside the circle: centreX - h <= x <= centreX + h. Mask the rest of the line.
        const int h = closed >= CLOSED ? -1 : circleHalfWidth(r, top + y - centreY);
        if (h < 0)
        {
            out.lines[y] = FULL_LINE;
            continue;
        }
        const int left = centreX - h, right = centreX + h + 1;
        if (left >= W || right <= 0) // the circle's run is off this screen
        {
            out.lines[y] = FULL_LINE;
            continue;
        }
        const uint16_t win0 = left > 0 ? maskSpan(0, left) : 0;
        const uint16_t win1 = right < W ? maskSpan(right, W) : 0;
        out.lines[y] = win0 | uint32_t(win1) << 16;
    }
    out.lines[lines] = out.lines[0]; // the HBlank after the last line copies one more
}

void wipe(Side from, int closed, Engine screen, const ScreenLayout &layout, WindowMask &out)
{
    const int top = layout.worldTop[int(screen)], lines = layout.height;
    const int worldBottom = layout.worldTop[ENGINE_COUNT - 1] + layout.height;
    const int span = worldBottom - layout.worldTop[0]; // both screens and the gap, for Top / Bottom
    for (int y = 0; y < lines; y++)
        switch (from)
        {
        case Side::Left:
            out.lines[y] = horizontalRun(W * closed / CLOSED, true);
            break;
        case Side::Right:
            out.lines[y] = horizontalRun(W - W * closed / CLOSED, false);
            break;
        case Side::Top:
        case Side::Bottom:
        {
            const int wy = top + y - layout.worldTop[0];
            const int edge = span * closed / CLOSED;
            const bool in = from == Side::Top ? wy < edge : wy >= span - edge;
            out.lines[y] = in ? FULL_LINE : 0;
            break;
        }
        }
    out.lines[lines] = out.lines[0]; // the HBlank after the last line copies one more
}

void uncovered(int dx, int dy, int lines, WindowMask &out)
{
    const uint32_t columns = dx > 0 ? horizontalRun(dx, true) : dx < 0 ? horizontalRun(W + dx, false) : 0;
    for (int y = 0; y < lines; y++)
        out.lines[y] = (dy > 0 && y < dy) || (dy < 0 && y >= lines + dy) ? FULL_LINE : columns;
    out.lines[lines] = out.lines[0];
}

} // namespace window_mask
