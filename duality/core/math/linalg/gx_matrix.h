// A matrix as the DS geometry engine takes it: 20.12 words (fx12's raw values) in the order the
// MTX_LOAD_4x3 / MTX_MULT_4x3 (12 words) and MTX_LOAD_4x4 / MTX_MULT_4x4 (16 words) commands read
// them (GBATEK, "DS 3D Matrix Load/Multiply").
//
// The hardware multiplies a ROW vector by the matrix, [x y z 1] H, so H is the transpose of the
// column-vector matrices in Transform3D and Projection. Sent row by row, H's rows are therefore our
// columns, in order:
//   4x3: basis.x, basis.y, basis.z, origin           (the fourth column, 0 0 0 1, is implied)
//   4x4: Projection's columns x, y, z, w
//
// One template for both sizes: Columns is H's column count (3 or 4); there are always 4 rows.

#pragma once

#include <cstdint>

template <int Columns>
struct GxMatrix
{
    static_assert(Columns == 3 || Columns == 4, "the geometry engine loads 4x3 and 4x4 matrices");
    static constexpr int WORD_COUNT = 4 * Columns;

    int32_t words[WORD_COUNT] = {};

    constexpr bool operator==(const GxMatrix &) const = default;
};

using GxMatrix4x3 = GxMatrix<3>;
using GxMatrix4x4 = GxMatrix<4>;
