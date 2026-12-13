#include "duality/core/navigation/navigation_grid.h"

#include "duality/core/navigation/grid_walks.h"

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
    return grid_walks::lineOpen(*this, from, to, cellsVisited);
}

int NavigationGrid::nearestOpen(int at, int radius) const { return grid_walks::nearestOpen(*this, at, radius); }
