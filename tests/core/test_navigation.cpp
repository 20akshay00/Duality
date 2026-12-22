// Tests for G12a: the grid search (PathSearch over NavigationGrid), string pulling and the
// navigation queue, on small hand-made grids.

#include "duality/core/navigation/navigation_grid.h"
#include "duality/core/navigation/navigation_queue.h"
#include "tests/check.h"

#include <cstring>
#include <string>

namespace {

// A grid from rows of text: '#' blocked, anything else open.
struct TextGrid
{
    uint8_t bits[64] = {};
    SearchNode nodes[512];
    OpenEntry open[512];
    NavigationGrid grid;
    SearchMemory memory{nodes, open, 512};

    TextGrid(std::initializer_list<const char *> rows)
    {
        const int w = int(std::strlen(*rows.begin())), h = int(rows.size());
        grid = NavigationGrid(w, h, bits);
        int y = 0;
        for (const char *row : rows)
        {
            for (int x = 0; x < w; ++x)
                grid.setBlocked(x, y, row[x] == '#');
            ++y;
        }
    }
    int at(int x, int y) const { return grid.node(x, y); }

    // Runs a search to the end in steps of `budget`; returns its status.
    SearchStatus run(PathSearch<NavigationGrid> &search, int from, int to, int budget = 1 << 20)
    {
        search.begin(from, to);
        while (search.step(budget) == SearchStatus::Running) {}
        return search.status();
    }

    // The found path's cells from the goal back to the start, as a string of node numbers.
    int pathLength(const PathSearch<NavigationGrid> &search) const
    {
        int n = 1;
        for (int at = search.goal(); at != search.start(); at = search.from(at))
            ++n;
        return n;
    }
};

bool samePath(const PathSearch<NavigationGrid> &a, int aGoal, const int *cells, int count)
{
    int at = aGoal;
    for (int i = 0; i < count; ++i)
    {
        if (at != cells[i])
            return false;
        at = a.from(at);
    }
    return true;
}

} // namespace

TEST(navigation_search_goes_straight_on_open_ground)
{
    TextGrid t({"......", "......"});
    PathSearch<NavigationGrid> search(t.grid, t.memory);
    CHECK(t.run(search, t.at(0, 0), t.at(5, 0)) == SearchStatus::Found);
    CHECK(search.cost() == 5 * NavigationGrid::STRAIGHT);
    CHECK(search.expansions() == 6); // the exact estimate leaves nothing to explore
    CHECK(t.pathLength(search) == 6);
}

TEST(navigation_search_goes_around_a_wall)
{
    TextGrid t({".....",
                "..#..",
                "..#..",
                "....."});
    PathSearch<NavigationGrid> search(t.grid, t.memory);
    CHECK(t.run(search, t.at(0, 1), t.at(4, 1)) == SearchStatus::Found);
    // Up over the wall's top: diagonal, straight, diagonal (it can't cut the wall's corner).
    CHECK(search.cost() == 2 * NavigationGrid::DIAGONAL + 2 * NavigationGrid::STRAIGHT);
    for (int at = search.goal(); at != search.start(); at = search.from(at))
        CHECK(!t.grid.blocked(t.grid.nodeX(at), t.grid.nodeY(at)));
}

TEST(navigation_search_reports_no_path)
{
    TextGrid t({"..#..",
                "..#..",
                "..#.."});
    PathSearch<NavigationGrid> search(t.grid, t.memory);
    CHECK(t.run(search, t.at(0, 0), t.at(4, 2)) == SearchStatus::NoPath);
}

TEST(navigation_diagonals_never_cut_a_corner)
{
    // Two blocks touching at a corner: the diagonal between them is closed.
    TextGrid t({"#.",
                ".#"});
    PathSearch<NavigationGrid> search(t.grid, t.memory);
    CHECK(t.run(search, t.at(1, 0), t.at(0, 1)) == SearchStatus::NoPath);
    int cells = 0;
    CHECK(!t.grid.lineOpen(t.at(1, 0), t.at(0, 1), cells));
}

TEST(navigation_search_in_one_step_or_many_finds_the_same_path)
{
    TextGrid t({"..........",
                ".####.###.",
                "....#...#.",
                ".##.###.#.",
                "..#.....#.",
                "..######..",
                ".........."});
    PathSearch<NavigationGrid> search(t.grid, t.memory);
    CHECK(t.run(search, t.at(0, 0), t.at(5, 4)) == SearchStatus::Found);
    int cells[64], count = 0;
    for (int at = search.goal();; at = search.from(at))
    {
        cells[count++] = at;
        if (at == search.start())
            break;
    }
    const int expansions = search.expansions();
    for (int budget : {1, 3, 7})
    {
        CHECK(t.run(search, t.at(0, 0), t.at(5, 4), budget) == SearchStatus::Found);
        CHECK(search.expansions() == expansions);
        CHECK(samePath(search, search.goal(), cells, count));
    }
}

TEST(navigation_line_of_sight_walks_every_cell_it_touches)
{
    TextGrid t({".....",
                "...#.",
                "....."});
    int cells = 0;
    CHECK(t.grid.lineOpen(t.at(0, 0), t.at(4, 0), cells));
    CHECK(!t.grid.lineOpen(t.at(0, 2), t.at(4, 0), cells)); // passes through (3, 1)
    CHECK(t.grid.lineOpen(t.at(0, 2), t.at(4, 2), cells));
}

TEST(navigation_string_pulling_keeps_only_corners)
{
    TextGrid t({"......",
                ".####.",
                "......"});
    PathSearch<NavigationGrid> search(t.grid, t.memory);
    CHECK(t.run(search, t.at(0, 0), t.at(5, 2)) == SearchStatus::Found);
    PathPoints points;
    StringPull<NavigationGrid> pull;
    pull.begin(t.grid, search, points);
    int spent = 0;
    while (!pull.step(1, spent)) {}
    // Around either end of the bar: one corner, then the goal.
    CHECK(points.count == 2);
    CHECK(points.nodes[1] == t.at(5, 2));
    CHECK(!points.truncated);
    CHECK(points.nodes[0] == t.at(5, 0) || points.nodes[0] == t.at(0, 2));
    CHECK(spent > 0);
}

TEST(navigation_string_pulling_keeps_the_points_nearest_the_start)
{
    // A zigzag with more corners than a path holds.
    TextGrid t({"................................",
                "#.#.#.#.#.#.#.#.#.#.#.#.#.#.#.#.",
                "................................",
                ".#.#.#.#.#.#.#.#.#.#.#.#.#.#.#.#",
                "................................"});
    PathSearch<NavigationGrid> search(t.grid, t.memory);
    // Down and up through the gaps can't be pulled straight: force a winding path.
    CHECK(t.run(search, t.at(0, 0), t.at(31, 4)) == SearchStatus::Found);
    PathPoints points;
    StringPull<NavigationGrid> pull;
    pull.begin(t.grid, search, points);
    int spent = 0;
    while (!pull.step(100, spent)) {}
    CHECK(points.count >= 1 && points.count <= PathPoints::MAX_PATH_POINTS);
    if (points.truncated)
        CHECK(points.count == PathPoints::MAX_PATH_POINTS && points.nodes[points.count - 1] != t.at(31, 4));
    else
        CHECK(points.nodes[points.count - 1] == t.at(31, 4));
}

TEST(navigation_queue_moves_ends_out_of_walls)
{
    TextGrid t({"....",
                ".##.",
                "...."});
    NavigationQueue<NavigationGrid> queue(t.grid, t.memory);
    NavigationRequest r;
    queue.submit(r, t.at(0, 0), t.at(1, 1)); // goal in the wall
    queue.process(1000);
    CHECK(r.state == RequestState::Found);
    CHECK(!t.grid.blocked(t.grid.nodeX(r.goal), t.grid.nodeY(r.goal)));

    TextGrid sealed({"#####",
                     "#####",
                     "#####",
                     "#####",
                     "#####",
                     "....."});
    NavigationQueue<NavigationGrid> q2(sealed.grid, sealed.memory);
    q2.submit(r, sealed.at(0, 5), sealed.at(2, 1)); // 4 rows into rock: nothing open within 2
    q2.process(1000);
    CHECK(r.state == RequestState::NoPath);
}

TEST(navigation_queue_spreads_requests_over_frames)
{
    TextGrid t({"................",
                ".##############.",
                "................"});
    NavigationQueue<NavigationGrid> queue(t.grid, t.memory);
    NavigationRequest a, b, c;
    queue.submit(a, t.at(0, 0), t.at(15, 2));
    queue.submit(b, t.at(15, 0), t.at(0, 2));
    queue.submit(c, t.at(0, 2), t.at(15, 0));
    int frames = 0;
    while (!queue.idle() && frames < 100)
    {
        queue.process(8);
        ++frames;
    }
    CHECK(frames > 3); // too much work for one frame's budget
    CHECK(a.state == RequestState::Found && b.state == RequestState::Found && c.state == RequestState::Found);
    queue.submit(a, t.at(0, 0), t.at(15, 2));
    queue.cancel(a);
    CHECK(a.state == RequestState::Idle && queue.idle());
    CHECK(t.memory.user == nullptr);
}

namespace {

// Runs one request through a queue to the end at `budget` a frame; the corner points as "x,y x,y".
struct QueueRun
{
    RequestState state;
    int expansions, frames, units;
    std::string points;
};

QueueRun runQueue(TextGrid &t, int sx, int sy, int gx, int gy, int budget)
{
    NavigationQueue<NavigationGrid> queue(t.grid, t.memory);
    NavigationRequest r;
    queue.submit(r, t.at(sx, sy), t.at(gx, gy));
    QueueRun run{RequestState::Idle, 0, 0, 0, ""};
    while (!queue.idle())
    {
        run.units += queue.process(budget);
        ++run.frames;
    }
    run.state = r.state;
    run.expansions = r.expansions;
    for (int i = 0; i < r.points.count; ++i)
        run.points += (i ? " " : "") + std::to_string(t.grid.nodeX(r.points.nodes[i])) + "," +
                      std::to_string(t.grid.nodeY(r.points.nodes[i]));
    return run;
}

} // namespace

// The docs site's navigation guide copies the search into JavaScript for its widgets
// (site/_static/widgets/navigation-search.js); tools/test_navigation_widgets.js checks that copy
// against these same numbers. When a change to the search changes them, update both.
TEST(navigation_matches_the_site_widgets)
{
    TextGrid snake({"..........#.........",
                    ".########.#.#######.",
                    ".#......#.#.#.....#.",
                    ".#.####.#...#.###.#.",
                    ".#.#..#.#####.#.#.#.",
                    ".#.#.##.......#.#.#.",
                    ".#.#....#######.#.#.",
                    ".#.######.......#.#.",
                    ".#........#######.#.",
                    ".##########........."});
    const QueueRun s = runQueue(snake, 0, 0, 5, 4, 16);
    CHECK(s.state == RequestState::Found);
    CHECK(s.expansions == 83 && s.frames == 22 && s.units == 395);
    CHECK(s.points == "9,0 9,3 11,3 11,0 19,0 19,9 17,9 17,2 13,2 13,5 7,5 7,6 4,6 4,4 5,4");

    TextGrid zigzag({"................................",
                     "#.#.#.#.#.#.#.#.#.#.#.#.#.#.#.#.",
                     "................................",
                     ".#.#.#.#.#.#.#.#.#.#.#.#.#.#.#.#",
                     "................................"});
    const QueueRun z = runQueue(zigzag, 0, 0, 31, 4, 1000);
    CHECK(z.expansions == 93 && z.units == 573);
    CHECK(z.points == "29,0 29,2 30,2 30,4 31,4");

    TextGrid maze({"..........",
                   ".####.###.",
                   "....#...#.",
                   ".##.###.#.",
                   "..#.....#.",
                   "..######..",
                   ".........."});
    const QueueRun m = runQueue(maze, 0, 0, 5, 4, 7);
    CHECK(m.expansions == 15 && m.frames == 6 && m.units == 41);
    CHECK(m.points == "0,2 3,2 3,4 5,4");
}
