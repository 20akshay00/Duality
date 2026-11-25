#include "duality/render/cover.h"

#include "duality/core/math/geometry.h"

#include <algorithm>

namespace {

constexpr int W = 256;
constexpr int COVERED = cover::FULL;
const uint32_t FULL_LINE = coverRun(0, 128) | uint32_t(coverRun(128, 256)) << 16; // 256 pixels: both windows

// Cover x < edge (from the left) or x >= edge (from the right) on one line.
uint32_t horizontalRun(int edge, bool fromLeft)
{
    edge = std::clamp(edge, 0, W);
    if (fromLeft ? edge >= W : edge <= 0)
        return FULL_LINE;
    return fromLeft ? coverRun(0, edge) : coverRun(edge, W);
}

} // namespace

namespace cover {

void iris(int centreX, int centreY, int covered, Screen screen, const ScreenLayout &layout, CoverTable &out)
{
    const int top = layout.worldTop[int(screen)], lines = layout.height;
    const int worldBottom = layout.worldTop[SCREEN_COUNT - 1] + layout.height;
    // The radius shrinks linearly from the farthest corner of either screen to 0.
    const int64_t rMax = farthestCorner(centreX, centreY, 0, layout.worldTop[0], W, worldBottom);
    const int64_t r = rMax * (COVERED - covered) / COVERED;
    for (int y = 0; y < lines; y++)
    {
        // Inside the circle: centreX - h <= x <= centreX + h. Cover the rest of the line.
        const int h = covered >= COVERED ? -1 : circleHalfWidth(r, top + y - centreY);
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
        const uint16_t win0 = left > 0 ? coverRun(0, left) : 0;
        const uint16_t win1 = right < W ? coverRun(right, W) : 0;
        out.lines[y] = win0 | uint32_t(win1) << 16;
    }
    out.lines[lines] = out.lines[0]; // the HBlank after the last line copies one more
}

void wipe(Side from, int covered, Screen screen, const ScreenLayout &layout, CoverTable &out)
{
    const int top = layout.worldTop[int(screen)], lines = layout.height;
    const int worldBottom = layout.worldTop[SCREEN_COUNT - 1] + layout.height;
    const int span = worldBottom - layout.worldTop[0]; // both screens and the gap, for Top / Bottom
    for (int y = 0; y < lines; y++)
        switch (from)
        {
        case Side::Left:
            out.lines[y] = horizontalRun(W * covered / COVERED, true);
            break;
        case Side::Right:
            out.lines[y] = horizontalRun(W - W * covered / COVERED, false);
            break;
        case Side::Top:
        case Side::Bottom:
        {
            const int wy = top + y - layout.worldTop[0];
            const int edge = span * covered / COVERED;
            const bool in = from == Side::Top ? wy < edge : wy >= span - edge;
            out.lines[y] = in ? FULL_LINE : 0;
            break;
        }
        }
    out.lines[lines] = out.lines[0]; // the HBlank after the last line copies one more
}

} // namespace cover
