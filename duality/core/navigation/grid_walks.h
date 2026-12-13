// The two walks over a grid that every grid data source shares (NavigationGrid, NavigationHeightGrid):
// a straight line between two cells for string pulling, and the nearest open cell for a start or goal
// that lies in a wall. A grid provides nodeX / nodeY / node, blocked(x, y) (outside counts as blocked)
// and stepOpen(ax, ay, bx, by) (whether a step between two neighbouring open cells is allowed: always
// in 2D, within the height limit in 3D).

#pragma once

namespace grid_walks {

// Whether a straight line between two cells' centres crosses only open cells, stepping between them
// as stepOpen allows. Walks the line cell by cell (a supercover line: every cell it touches); where it
// passes exactly through a corner, both cells beside the corner must be open and reachable. Grows
// `cellsVisited` by the cells looked at (the work, for the queue's budget).
template <class Grid>
bool lineOpen(const Grid &g, int from, int to, int &cellsVisited)
{
    int x = g.nodeX(from), y = g.nodeY(from);
    const int dx = g.nodeX(to) - x, dy = g.nodeY(to) - y;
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
            const int ax = x + sx, by = y + sy;
            if (g.blocked(ax, y) || g.blocked(x, by))
                return false;
            if (!g.stepOpen(x, y, ax, y) || !g.stepOpen(x, y, x, by) || !g.stepOpen(ax, y, ax, by) ||
                !g.stepOpen(x, by, ax, by))
                return false;
            x = ax, y = by, ++ix, ++iy;
            ++cellsVisited;
            if (g.blocked(x, y))
                return false;
            continue;
        }
        const int px = x, py = y;
        if (toward < 0)
            x += sx, ++ix;
        else
            y += sy, ++iy;
        ++cellsVisited;
        if (g.blocked(x, y) || !g.stepOpen(px, py, x, y))
            return false;
    }
    return true;
}

// The nearest open cell within `radius` cells (Chebyshev distance), or -1. The cell itself when
// open; ties go to the first found, row by row.
template <class Grid>
int nearestOpen(const Grid &g, int at, int radius)
{
    const int cx = g.nodeX(at), cy = g.nodeY(at);
    for (int r = 0; r <= radius; ++r)
        for (int y = cy - r; y <= cy + r; ++y)
            for (int x = cx - r; x <= cx + r; ++x)
                if ((y == cy - r || y == cy + r || x == cx - r || x == cx + r) && !g.blocked(x, y))
                    return g.node(x, y);
    return -1;
}

} // namespace grid_walks
