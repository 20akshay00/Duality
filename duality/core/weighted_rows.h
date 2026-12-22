// WeightedRows: a data table's `weighted TABLE` cell (site/internals/game-data.md, "Data tables"): rows of
// another table, each with a whole-number weight, and `nothing` (nullptr) as one of the outcomes.
//
//     const tables::monsters::Row *m = tables::areas::meadow.encounters.pick();  // nullptr: nothing
//
// A choice's chance is its weight over the cell's total. pick() draws one number below the total and
// walks the choices, adding weights until the sum passes it: integers only, so the DS and the PC draw
// the same row from the same generator state. The walk is linear in the choices (a handful).

#pragma once

#include "duality/core/random.h"

#include <cstdint>

template <typename Row> struct WeightedRows
{
    struct Choice
    {
        const Row *row; // nullptr: nothing happens
        int32_t weight; // 1 or more
    };

    const Choice *choices;
    int count;
    int32_t total; // the weights' sum (0 when the cell is empty)

    // A row drawn by weight, or nullptr (a "nothing" choice, or an empty cell, which draws nothing from
    // the generator). Draws from Random::game() unless given a generator.
    const Row *pick() const { return pick(Random::game()); }
    const Row *pick(Random &random) const
    {
        if (total <= 0)
            return nullptr;
        int32_t left = random.range(0, total);
        for (int i = 0; i < count; i++)
        {
            if (left < choices[i].weight)
                return choices[i].row;
            left -= choices[i].weight;
        }
        return nullptr; // unreachable while total is the weights' sum
    }
};
