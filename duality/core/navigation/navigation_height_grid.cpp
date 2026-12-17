#include "duality/core/navigation/navigation_height_grid.h"

#include "duality/core/navigation/grid_walks.h"

NavigationHeightGrid::NavigationHeightGrid(int width, int height, const uint8_t *heights, uint8_t *flags,
                                           uint8_t need, int maxStepUnits)
    : width_(width), height_(height), shift_(NavigationGrid::strideShift(width)), maxStep_(maxStepUnits),
      need_(need), heights_(heights), flags_(flags)
{
    DL_ASSERT(width > 0 && height > 0 && (height << shift_) <= 65534,
              "navigation grid %dx%d: height x width rounded up to a power of two must be at most 65534", width,
              height);
}

void NavigationHeightGrid::setClosed(int x, int y, bool closed)
{
    DL_ASSERT(inside(x, y), "navigation cell (%d, %d) outside the %dx%d grid", x, y, width_, height_);
    uint8_t &f = flags_[node(x, y)];
    f = closed ? uint8_t(f | nav_cell::CLOSED) : uint8_t(f & ~nav_cell::CLOSED);
}

bool NavigationHeightGrid::lineOpen(int from, int to, int &cellsVisited) const
{
    return grid_walks::lineOpen(*this, from, to, cellsVisited);
}

int NavigationHeightGrid::nearestOpen(int at, int radius) const { return grid_walks::nearestOpen(*this, at, radius); }
