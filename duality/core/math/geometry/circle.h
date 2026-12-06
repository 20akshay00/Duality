// Which pixels a circle covers, in integers.

#pragma once

#include "duality/core/math/scalar/intrinsics.h"
#include "duality/core/math/scalar/scalar.h"

#include <cstdint>
#include <initializer_list>

// Half the width of a circle of radius r on a line dy away from its centre:
// the pixels centre - h .. centre + h are inside. -1 if the line misses the circle.
// (The DS computes the square root in hardware: hw::sqrt64.)
inline int circleHalfWidth(int64_t r, int64_t dy)
{
    if (r <= 0 || squared(dy) >= squared(r))
        return -1;
    return int(hw::sqrt64(uint64_t(squared(r) - squared(dy))));
}

// The distance from (x, y) to the farthest of the corners of [x0, x1] x [y0, y1],
// rounded up: the radius at which a circle around (x, y) covers the whole rectangle.
inline int64_t farthestCorner(int64_t x, int64_t y, int64_t x0, int64_t y0, int64_t x1, int64_t y1)
{
    int64_t far = 0;
    for (int64_t cx : {x0, x1})
        for (int64_t cy : {y0, y1})
        {
            const int64_t d = squared(cx - x) + squared(cy - y);
            far = d > far ? d : far;
        }
    return int64_t(hw::sqrt64(uint64_t(far))) + 1;
}
