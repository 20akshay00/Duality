// Checks the navigation guide's JavaScript copy of the engine's path finding
// (site/_static/widgets/navigation-search.js) against the engine: the same grids, requests and
// budgets give the same expansions, frames, units and corner points. The expected numbers are the
// engine's, and tests/core/test_navigation.cpp (navigation_matches_the_site_widgets) checks them
// too, so a change to the engine's search fails there first and points here.
//
//     node tools/test_navigation_widgets.js

"use strict";
const path = require("path");
const nav = require(path.join(__dirname, "..", "site", "_static", "widgets", "navigation-search.js"));

const MAZE = ["..........", ".####.###.", "....#...#.", ".##.###.#.", "..#.....#.", "..######..", ".........."];
const ZIGZAG = ["................................", "#.#.#.#.#.#.#.#.#.#.#.#.#.#.#.#.", "................................",
                ".#.#.#.#.#.#.#.#.#.#.#.#.#.#.#.#", "................................"];
const SNAKE = ["..........#.........", ".########.#.#######.", ".#......#.#.#.....#.", ".#.####.#...#.###.#.",
               ".#.#..#.#####.#.#.#.", ".#.#.##.......#.#.#.", ".#.#....#######.#.#.", ".#.######.......#.#.",
               ".#........#######.#.", ".##########........."];
const SEALED = ["#####", "#####", "#####", "#####", "#####", "....."];

// [name, rows, start, goal, budget, state, expansions, frames, units, points]
const CASES = [
  ["maze", MAZE, [0, 0], [5, 4], 1000, "found", 15, 1, 41, "0,2 3,2 3,4 5,4"],
  ["maze in steps of 7", MAZE, [0, 0], [5, 4], 7, "found", 15, 6, 41, "0,2 3,2 3,4 5,4"],
  ["bar", ["......", ".####.", "......"], [0, 0], [5, 2], 1000, "found", 9, 1, 33, "5,0 5,2"],
  ["zigzag", ZIGZAG, [0, 0], [31, 4], 1000, "found", 93, 1, 573, "29,0 29,2 30,2 30,4 31,4"],
  ["snake", SNAKE, [0, 0], [5, 4], 1000, "found", 83, 1, 395,
   "9,0 9,3 11,3 11,0 19,0 19,9 17,9 17,2 13,2 13,5 7,5 7,6 4,6 4,4 5,4"],
  ["snake in steps of 16", SNAKE, [0, 0], [5, 4], 16, "found", 83, 22, 395,
   "9,0 9,3 11,3 11,0 19,0 19,9 17,9 17,2 13,2 13,5 7,5 7,6 4,6 4,4 5,4"],
  ["sealed", SEALED, [0, 5], [2, 1], 1000, "nopath", 0, 1, 0, ""],
  ["goal in a wall", ["....", ".##.", "...."], [0, 0], [1, 1], 1000, "found", 1, 1, 1, "0,0"],
];

let failed = 0;
for (const [name, rows, [sx, sy], [gx, gy], budget, state, expansions, frames, units, points] of CASES) {
  const g = nav.gridFromText(rows), q = nav.makeQueue(g), r = {};
  q.submit(r, g.node(sx, sy), g.node(gx, gy));
  let f = 0, u = 0;
  while (!q.idle()) { u += q.process(budget); ++f; }
  const got = r.points.nodes.map(n => g.nodeX(n) + "," + g.nodeY(n)).join(" ");
  const want = { state, expansions, frames, units, points }, have = { state: r.state, expansions: r.expansions, frames: f, units: u, points: got };
  const wrong = Object.keys(want).filter(k => want[k] !== have[k]);
  if (wrong.length) {
    ++failed;
    console.log(`FAIL ${name}: ` + wrong.map(k => `${k} ${JSON.stringify(have[k])}, engine ${JSON.stringify(want[k])}`).join("; "));
  }
}
console.log(failed ? `${failed} of ${CASES.length} failed` : `all ${CASES.length} match the engine`);
process.exit(failed ? 1 : 0);
