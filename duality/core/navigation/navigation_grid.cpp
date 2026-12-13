#include "duality/core/navigation/navigation_grid.h"

NavigationGrid::NavigationGrid(int width, int height, uint8_t *bits)
    : width_(width), height_(height), shift_(strideShift(width)), bits_(bits)
{
    DL_ASSERT(width > 0 && height > 0 && (height << shift_) <= 65534,
              "navigation grid %dx%d: height x width rounded up to a power of two must be at most 65534", width,
              height);
}

void NavigationGrid::setBlocked(int x, int y, bool blocked)
{
    DL_ASSERT(inside(x, y), "navigation cell (%d, %d) outside the %dx%d grid", x, y, width_, height_);
    const int i = node(x, y);
    const uint8_t bit = uint8_t(1u << (i & 7));
    bits_[i >> 3] = blocked ? uint8_t(bits_[i >> 3] | bit) : uint8_t(bits_[i >> 3] & ~bit);
}

bool NavigationGrid::lineOpen(int from, int to, int &cellsVisited) const
{
    int x = nodeX(from), y = nodeY(from);
    const int dx = nodeX(to) - x, dy = nodeY(to) - y;
    const int nx = dx < 0 ? -dx : dx, ny = dy < 0 ? -dy : dy;
    const int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
    // Step to whichever cell border the line meets next: comparing (0.5 + ix) / nx with
    // (0.5 + iy) / ny, multiplied out to integers. Equal means a corner.
    for (int ix = 0, iy = 0; ix < nx || iy < ny;)
    {
        const int toward = (1 + 2 * ix) * ny - (1 + 2 * iy) * nx;
        if (toward == 0)
        {
            cellsVisited += 2;
            if (blocked(x + sx, y) || blocked(x, y + sy))
                return false;
            x += sx, y += sy, ++ix, ++iy;
        }
        else if (toward < 0)
            x += sx, ++ix;
        else
            y += sy, ++iy;
        ++cellsVisited;
        if (blocked(x, y))
            return false;
    }
    return true;
}

int NavigationGrid::nearestOpen(int at, int radius) const
{
    const int cx = nodeX(at), cy = nodeY(at);
    for (int r = 0; r <= radius; ++r)
        for (int y = cy - r; y <= cy + r; ++y)
            for (int x = cx - r; x <= cx + r; ++x)
                if ((y == cy - r || y == cy + r || x == cx - r || x == cx + r) && !blocked(x, y))
                    return node(x, y);
    return -1;
}
