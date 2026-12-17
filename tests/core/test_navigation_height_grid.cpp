// Tests for G12b's data source: PathSearch and the queue over a NavigationHeightGrid, on small
// hand-made grids with heights (stairs, a ledge too high, a low wall a flier crosses).

#include "duality/core/navigation/navigation_height_grid.h"
#include "duality/core/navigation/navigation_queue.h"
#include "tests/check.h"

#include <cstring>

namespace {

// A grid from rows of text: a digit is a floor that height (walk and fly), a letter a cell only
// fliers use ('a' height 0, 'b' 1, ...), '#' neither.
struct HeightText
{
    uint8_t heights[256] = {}, flags[256] = {};
    SearchNode nodes[256];
    OpenEntry open[256];
    SearchMemory memory{nodes, open, 256};
    NavigationHeightGrid walk, fly;

    HeightText(std::initializer_list<const char *> rows, int maxStep = 1)
    {
        const int w = int(std::strlen(*rows.begin())), h = int(rows.size());
        const int shift = NavigationGrid::strideShift(w);
        int y = 0;
        for (const char *row : rows)
        {
            for (int x = 0; x < w; ++x)
            {
                const char c = row[x];
                const int n = (y << shift) | x;
                if (c >= '0' && c <= '9')
                    heights[n] = uint8_t(c - '0'), flags[n] = nav_cell::BAKED;
                else if (c >= 'a' && c <= 'j')
                    heights[n] = uint8_t(c - 'a'), flags[n] = nav_cell::FLYABLE;
            }
            ++y;
        }
        walk = NavigationHeightGrid(w, h, heights, flags, nav_cell::WALKABLE, maxStep);
        fly = NavigationHeightGrid(w, h, heights, flags, nav_cell::FLYABLE, NavigationHeightGrid::NO_STEP_LIMIT);
    }

    // The path's points (nodes) from start to goal, or {} with no path.
    std::vector<int> path(const NavigationHeightGrid &g, int from, int to)
    {
        NavigationQueue<NavigationHeightGrid> queue(g, memory);
        NavigationRequest r;
        queue.submit(r, from, to);
        while (!queue.idle())
            queue.process(1 << 20);
        std::vector<int> out;
        if (r.state == RequestState::Found)
            for (int i = 0; i < r.points.count; ++i)
                out.push_back(r.points.nodes[i]);
        return out;
    }
};

} // namespace

TEST(height_grid_climbs_stairs_one_step_at_a_time)
{
    // Stairs up to the right, one unit a step: a walker with a one-unit limit goes straight up them.
    HeightText t({"01234", "01234"});
    const int from = t.walk.node(0, 0), to = t.walk.node(4, 0);
    const std::vector<int> p = t.path(t.walk, from, to);
    CHECK(!p.empty() && p.back() == to);
}

TEST(height_grid_ledge_too_high_is_walked_around)
{
    // A ledge three units up across the middle row, except a ramp at the right: the walker must
    // go round by the ramp; with a three-unit limit it steps straight up.
    HeightText t({"000000", "333321", "333333"});
    const int from = t.walk.node(0, 0), to = t.walk.node(0, 2);
    const std::vector<int> around = t.path(t.walk, from, to);
    CHECK(!around.empty());
    bool viaRamp = false;
    for (int n : around)
        viaRamp |= t.walk.nodeX(n) >= 4;
    CHECK(viaRamp);

    HeightText tall({"000000", "333321", "333333"}, 3);
    CHECK(tall.path(tall.walk, from, to).size() == 1); // one straight line
}

TEST(height_grid_flier_crosses_a_low_wall_the_walker_goes_around)
{
    // A wall down the middle ('b': fly-only cells), open only at the bottom for walkers.
    HeightText t({"00b00", "00b00", "00b00", "00000"});
    const int from = t.walk.node(0, 0), to = t.walk.node(4, 0);
    const std::vector<int> walked = t.path(t.walk, from, to);
    CHECK(walked.size() >= 2); // round the bottom: at least one corner
    const std::vector<int> flown = t.path(t.fly, from, to);
    CHECK(flown.size() == 1); // straight over
}

TEST(height_grid_line_open_refuses_a_step_too_high)
{
    // An open floor with one cell raised two units: a straight line across it is refused, so string
    // pulling never makes a run that skips the step.
    HeightText t({"00000", "00200", "00000"});
    int cells = 0;
    CHECK(!t.walk.lineOpen(t.walk.node(0, 1), t.walk.node(4, 1), cells));
    CHECK(t.walk.lineOpen(t.walk.node(0, 0), t.walk.node(4, 0), cells));
    CHECK(t.fly.lineOpen(t.fly.node(0, 1), t.fly.node(4, 1), cells)); // fliers ignore heights
    // The diagonal past the raised cell's corner: refused, as the search would.
    CHECK(!t.walk.lineOpen(t.walk.node(1, 0), t.walk.node(3, 2), cells));
}

TEST(height_grid_closed_cells_block_both_ways_and_open_again)
{
    HeightText t({"000", "000", "000"});
    for (int y = 0; y < 3; ++y)
        t.walk.setClosed(1, y, true); // a door across the middle column
    const int from = t.walk.node(0, 1), to = t.walk.node(2, 1);
    CHECK(t.path(t.walk, from, to).empty());
    CHECK(t.path(t.fly, from, to).empty()); // the same flags: closed for fliers too
    t.walk.setClosed(1, 1, false);
    CHECK(t.walk.flags(t.walk.node(1, 1)) == nav_cell::BAKED); // back to what the bake found
    CHECK(!t.path(t.walk, from, to).empty());
}
