// Tests for core/weighted_rows.h: a weighted table cell's pick() (F14b).

#include "duality/core/weighted_rows.h"
#include "tests/check.h"

namespace {

struct Monster
{
    int hp;
};

const Monster SLIME{12}, BAT{6};

} // namespace

// pick() takes one number below the total and walks the weights: slime holds [0, 3), nothing [3, 4),
// bat [4, 6). The same generator state gives the same row, as a replay needs.
TEST(weighted_rows_pick_by_one_draw_below_the_total)
{
    const WeightedRows<Monster>::Choice choices[] = {{&SLIME, 3}, {nullptr, 1}, {&BAT, 2}};
    const WeightedRows<Monster> cell{choices, 3, 6};
    Random picks(7), draws(7);
    int slimes = 0, nothings = 0;
    for (int i = 0; i < 600; i++)
    {
        const int n = draws.range(0, 6);
        const Monster *m = cell.pick(picks);
        CHECK(m == (n < 3 ? &SLIME : n < 4 ? nullptr : &BAT));
        slimes += m == &SLIME;
        nothings += m == nullptr;
    }
    CHECK(slimes > 250 && slimes < 350 && nothings > 60 && nothings < 140); // about 300 and 100
}

// An empty cell picks nothing and draws nothing, so it doesn't shift later draws.
TEST(weighted_rows_empty_cell_picks_nothing_without_drawing)
{
    const WeightedRows<Monster> empty{nullptr, 0, 0};
    Random a(3), b(3);
    CHECK(empty.pick(a) == nullptr);
    CHECK(a.next() == b.next());
}

// Random::game() is one generator for the whole program.
TEST(random_game_is_one_generator)
{
    CHECK(&Random::game() == &Random::game());
}
