// NavigationHeightGrid: the 3D data source for PathSearch (path_search.h), G12b. A grid of cells
// across the ground (x and z), each with a floor height and flags, baked on the PC from a level's
// collision (asset_pipeline/navigation/). Rows, steps, costs and the corner rule are NavigationGrid's
// (navigation_grid.h); what's new is per cell:
//
//   heights   one byte: the floor, in the region's height steps above its lowest floor
//   flags     one byte: WALKABLE and FLYABLE from the bake, CLOSED set at run time (a door shut)
//
// One grid object is one way of moving over the cells: a walker needs WALKABLE and may step at most
// `maxStepUnits` up or down between neighbours; a flier needs FLYABLE and ignores the heights. A
// region holds one of each over the same arrays, so closing a cell closes it for both.
//
// The arrays belong to the caller (a region node); the grid only reads them and writes `flags`.

#pragma once

#include "duality/core/assert.h"
#include "duality/core/math/scalar/intrinsics.h" // DL_HOT_HELPER
#include "duality/core/navigation/navigation_grid.h"

#include <cstdint>

namespace nav_cell {
constexpr uint8_t WALKABLE = 1; // floor, room to stand, no wall within the agent's radius
constexpr uint8_t FLYABLE = 2;  // nothing solid within the radius at the region's flight height
constexpr uint8_t CLOSED = 4;   // closed at run time (setBlocked): neither walks nor flies
constexpr uint8_t BAKED = WALKABLE | FLYABLE;
} // namespace nav_cell

class NavigationHeightGrid
{
public:
    static constexpr int STRAIGHT = NavigationGrid::STRAIGHT, DIAGONAL = NavigationGrid::DIAGONAL;
    static constexpr int NO_STEP_LIMIT = 255; // a flier's: any height difference

    NavigationHeightGrid() = default;
    // `heights` and `flags`: (height << strideShift(width)) bytes each, rows a power of two apart
    // (NavigationGrid::strideShift); both must outlive the grid. `need`: the flag a cell must have.
    NavigationHeightGrid(int width, int height, const uint8_t *heights, uint8_t *flags, uint8_t need,
                         int maxStepUnits);

    int width() const { return width_; }
    int height() const { return height_; }
    int nodeCount() const { return height_ << shift_; }
    int maxStepUnits() const { return maxStep_; }

    DL_HOT_HELPER int node(int x, int y) const { return (y << shift_) | x; }
    DL_HOT_HELPER int nodeX(int node) const { return node & ((1 << shift_) - 1); }
    DL_HOT_HELPER int nodeY(int node) const { return node >> shift_; }
    DL_HOT_HELPER bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < width_ && y < height_; }

    // Outside the grid, closed, or without this grid's flag counts as blocked.
    DL_HOT_HELPER bool blocked(int x, int y) const
    {
        if (!inside(x, y))
            return true;
        return (flags_[node(x, y)] & (need_ | nav_cell::CLOSED)) != need_;
    }
    // Whether the height difference between two cells allows a step (grid_walks.h asks).
    DL_HOT_HELPER bool stepOpen(int ax, int ay, int bx, int by) const
    {
        const int d = int(heights_[node(ax, ay)]) - int(heights_[node(bx, by)]);
        return (d < 0 ? -d : d) <= maxStep_;
    }
    int floorUnits(int node) const { return heights_[node]; }
    uint8_t flags(int node) const { return flags_[node]; }

    // Closes a cell (or opens it again, back to what the bake found).
    void setClosed(int x, int y, bool closed);

    // PathSearch's interface: visit(next, stepCost) for each open neighbour reachable in one step.
    template <class Visit>
    DL_HOT_HELPER void neighbours(int from, Visit &&visit) const
    {
        const int x = nodeX(from), y = nodeY(from);
        const int h = heights_[from];
        const int stride = 1 << shift_;
        // A straight step: the cell is open and within the step limit of this one.
        auto reach = [&](int cx, int cy, int n) DL_HOT_HELPER {
            if (blocked(cx, cy))
                return false;
            const int d = int(heights_[n]) - h;
            return (d < 0 ? -d : d) <= maxStep_;
        };
        const bool l = reach(x - 1, y, from - 1), r = reach(x + 1, y, from + 1);
        const bool u = reach(x, y - 1, from - stride), d = reach(x, y + 1, from + stride);
        if (l) visit(from - 1, STRAIGHT);
        if (r) visit(from + 1, STRAIGHT);
        if (u) visit(from - stride, STRAIGHT);
        if (d) visit(from + stride, STRAIGHT);
        // A diagonal: both side cells reachable, and the corner cell reachable from each of them.
        if (l && u && diagonalOpen(x - 1, y - 1, from - 1, from - stride))
            visit(from - stride - 1, DIAGONAL);
        if (r && u && diagonalOpen(x + 1, y - 1, from + 1, from - stride))
            visit(from - stride + 1, DIAGONAL);
        if (l && d && diagonalOpen(x - 1, y + 1, from - 1, from + stride))
            visit(from + stride - 1, DIAGONAL);
        if (r && d && diagonalOpen(x + 1, y + 1, from + 1, from + stride))
            visit(from + stride + 1, DIAGONAL);
    }

    // Octile distance, as NavigationGrid's (heights don't change the cost: a flight of stairs costs
    // its length across the ground).
    DL_HOT_HELPER int estimate(int from, int to) const
    {
        int dx = nodeX(from) - nodeX(to), dy = nodeY(from) - nodeY(to);
        dx = dx < 0 ? -dx : dx;
        dy = dy < 0 ? -dy : dy;
        return dx < dy ? DIAGONAL * dx + STRAIGHT * (dy - dx) : DIAGONAL * dy + STRAIGHT * (dx - dy);
    }

    // grid_walks::lineOpen with the step limit: a straight run never skips a step too high.
    bool lineOpen(int from, int to, int &cellsVisited) const;
    // grid_walks::nearestOpen.
    int nearestOpen(int node, int radius) const;

private:
    DL_HOT_HELPER bool diagonalOpen(int cx, int cy, int sideA, int sideB) const
    {
        if (blocked(cx, cy))
            return false;
        const int c = heights_[node(cx, cy)];
        const int a = int(heights_[sideA]) - c, b = int(heights_[sideB]) - c;
        return (a < 0 ? -a : a) <= maxStep_ && (b < 0 ? -b : b) <= maxStep_;
    }

    int width_ = 0, height_ = 0, shift_ = 0, maxStep_ = 0;
    uint8_t need_ = nav_cell::WALKABLE;
    const uint8_t *heights_ = nullptr;
    uint8_t *flags_ = nullptr;
};
