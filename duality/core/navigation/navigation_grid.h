// NavigationGrid: the first data source for PathSearch (path_search.h). A width x height
// grid of cells, each open or blocked (one bit), with 8 neighbours per cell.
//
// Step costs are integers, 10 straight and 14 diagonal (10 * sqrt(2), rounded), so the
// search never touches fixed point. A diagonal step needs both side cells open: a path never
// cuts a wall's corner, and lineOpen() keeps the same rule, so string pulling never makes a
// line the search itself would refuse.
//
// Rows are a power of two apart (`stride`, the width rounded up), so a node's x and y are a mask
// and a shift: the ARM9 has no divide instruction, and `node % width` in the estimate (called for
// every neighbour) made a node's expansion cost about 11 us on the DS. The node numbers past the
// width are never visited (blocked() says outside), but the search memory holds them.
//
// The blocked bits belong to the caller (a region node); the grid only reads and writes them.

#pragma once

#include "duality/core/assert.h"
#include "duality/core/math/scalar/intrinsics.h" // DL_HOT_HELPER

#include <cstdint>

class NavigationGrid
{
public:
    static constexpr int STRAIGHT = 10, DIAGONAL = 14;

    // The row stride for a width: the next power of two.
    static constexpr int strideShift(int width)
    {
        int shift = 0;
        while ((1 << shift) < width)
            ++shift;
        return shift;
    }
    // Bytes of blocked bits a grid of this size needs.
    static constexpr int bitBytes(int width, int height) { return ((height << strideShift(width)) + 7) / 8; }

    NavigationGrid() = default;
    // `bits`: bitBytes(width, height) bytes, 1 = blocked; must outlive the grid.
    NavigationGrid(int width, int height, uint8_t *bits);

    int width() const { return width_; }
    int height() const { return height_; }
    // Node numbers run up to this (height x stride), some of them past the width.
    int nodeCount() const { return height_ << shift_; }

    DL_HOT_HELPER int node(int x, int y) const { return (y << shift_) | x; }
    DL_HOT_HELPER int nodeX(int node) const { return node & ((1 << shift_) - 1); }
    DL_HOT_HELPER int nodeY(int node) const { return node >> shift_; }
    DL_HOT_HELPER bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < width_ && y < height_; }

    // Outside the grid counts as blocked.
    DL_HOT_HELPER bool blocked(int x, int y) const
    {
        if (!inside(x, y))
            return true;
        const int i = node(x, y);
        return (bits_[i >> 3] >> (i & 7)) & 1;
    }
    void setBlocked(int x, int y, bool blocked);

    // PathSearch's interface: visit(next, stepCost) for each open neighbour.
    template <class Visit>
    DL_HOT_HELPER void neighbours(int from, Visit &&visit) const
    {
        const int x = nodeX(from), y = nodeY(from);
        // Straight steps first; a diagonal is open only when both its side cells are.
        const bool l = !blocked(x - 1, y), r = !blocked(x + 1, y);
        const bool u = !blocked(x, y - 1), d = !blocked(x, y + 1);
        if (l) visit(from - 1, STRAIGHT);
        if (r) visit(from + 1, STRAIGHT);
        const int stride = 1 << shift_;
        if (u) visit(from - stride, STRAIGHT);
        if (d) visit(from + stride, STRAIGHT);
        if (l && u && !blocked(x - 1, y - 1)) visit(from - stride - 1, DIAGONAL);
        if (r && u && !blocked(x + 1, y - 1)) visit(from - stride + 1, DIAGONAL);
        if (l && d && !blocked(x - 1, y + 1)) visit(from + stride - 1, DIAGONAL);
        if (r && d && !blocked(x + 1, y + 1)) visit(from + stride + 1, DIAGONAL);
    }

    // Octile distance: the exact cost between two cells on an open grid, so the search
    // expands no node it doesn't need to there.
    DL_HOT_HELPER int estimate(int from, int to) const
    {
        int dx = nodeX(from) - nodeX(to), dy = nodeY(from) - nodeY(to);
        dx = dx < 0 ? -dx : dx;
        dy = dy < 0 ? -dy : dy;
        return dx < dy ? DIAGONAL * dx + STRAIGHT * (dy - dx) : DIAGONAL * dy + STRAIGHT * (dx - dy);
    }

    // Whether a straight line between two cells' centres crosses only open cells. Walks the
    // line cell by cell (a supercover line: every cell it touches); where it passes exactly
    // through a corner, both cells beside the corner must be open. `cellsVisited` grows by the
    // cells looked at (the work, for the queue's budget).
    bool lineOpen(int from, int to, int &cellsVisited) const;

    // The nearest open cell within `radius` cells (Chebyshev distance), or -1. The cell itself
    // when open; ties go to the first found, row by row.
    int nearestOpen(int node, int radius) const;

private:
    int width_ = 0, height_ = 0, shift_ = 0;
    uint8_t *bits_ = nullptr;
};
