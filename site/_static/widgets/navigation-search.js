// The engine's 2D path finding, rewritten in JavaScript for the navigation guide's widgets
// (site/guides/navigation.md: door-too-narrow.js, ten-enemies.js). Not a widget itself: the two
// widgets load it, and tools/test_navigation_widgets.js runs it in Node.
//
// It copies duality/core/navigation/: NavigationGrid (8 neighbours, costs 10 and 14, octile
// estimate, no corner cutting, rows a power of two apart), PathSearch (A*; ties go to the deeper
// node, then the lower node number), StringPull (corners kept from the goal back, at most 32
// nearest the start), grid_walks (lineOpen, nearestOpen) and NavigationQueue (requests in order,
// a budget of units a frame, ends snapped within 2 cells). Keep the two the same: the Node test
// checks this file against numbers the engine's own test (tests/core/test_navigation.cpp,
// navigation_matches_the_site_widgets) checks too.

(function () {
  "use strict";

  const STRAIGHT = 10, DIAGONAL = 14, MAX_PATH_POINTS = 32, SNAP_RADIUS = 2;

  // A width x height grid; blocked cells are set with setBlocked(x, y, true).
  function makeGrid(width, height) {
    let shift = 0;
    while ((1 << shift) < width) ++shift;
    const bits = new Uint8Array(height << shift);
    const g = {
      width, height, shift,
      nodeCount: () => height << shift,
      node: (x, y) => (y << shift) | x,
      nodeX: n => n & ((1 << shift) - 1),
      nodeY: n => n >> shift,
      inside: (x, y) => x >= 0 && y >= 0 && x < width && y < height,
      blocked: (x, y) => !g.inside(x, y) || bits[g.node(x, y)] === 1,
      setBlocked: (x, y, b) => { if (g.inside(x, y)) bits[g.node(x, y)] = b ? 1 : 0; },
      neighbours(from, visit) {
        const x = g.nodeX(from), y = g.nodeY(from), stride = 1 << shift;
        const l = !g.blocked(x - 1, y), r = !g.blocked(x + 1, y);
        const u = !g.blocked(x, y - 1), d = !g.blocked(x, y + 1);
        if (l) visit(from - 1, STRAIGHT);
        if (r) visit(from + 1, STRAIGHT);
        if (u) visit(from - stride, STRAIGHT);
        if (d) visit(from + stride, STRAIGHT);
        if (l && u && !g.blocked(x - 1, y - 1)) visit(from - stride - 1, DIAGONAL);
        if (r && u && !g.blocked(x + 1, y - 1)) visit(from - stride + 1, DIAGONAL);
        if (l && d && !g.blocked(x - 1, y + 1)) visit(from + stride - 1, DIAGONAL);
        if (r && d && !g.blocked(x + 1, y + 1)) visit(from + stride + 1, DIAGONAL);
      },
      estimate(from, to) {
        const dx = Math.abs(g.nodeX(from) - g.nodeX(to)), dy = Math.abs(g.nodeY(from) - g.nodeY(to));
        return dx < dy ? DIAGONAL * dx + STRAIGHT * (dy - dx) : DIAGONAL * dy + STRAIGHT * (dx - dy);
      },
      // grid_walks::lineOpen; returns [open, cells looked at].
      lineOpen(from, to) {
        let x = g.nodeX(from), y = g.nodeY(from), cells = 0;
        const dx = g.nodeX(to) - x, dy = g.nodeY(to) - y;
        const nx = Math.abs(dx), ny = Math.abs(dy), sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
        for (let ix = 0, iy = 0; ix < nx || iy < ny;) {
          const toward = (1 + 2 * ix) * ny - (1 + 2 * iy) * nx;
          if (toward === 0) {
            cells += 2;
            const ax = x + sx, by = y + sy;
            if (g.blocked(ax, y) || g.blocked(x, by)) return [false, cells];
            x = ax; y = by; ++ix; ++iy; ++cells;
            if (g.blocked(x, y)) return [false, cells];
            continue;
          }
          if (toward < 0) { x += sx; ++ix; } else { y += sy; ++iy; }
          ++cells;
          if (g.blocked(x, y)) return [false, cells];
        }
        return [true, cells];
      },
      // grid_walks::nearestOpen: the nearest open cell within `radius` (Chebyshev), row by row, or -1.
      nearestOpen(at, radius) {
        const cx = g.nodeX(at), cy = g.nodeY(at);
        for (let r = 0; r <= radius; ++r)
          for (let y = cy - r; y <= cy + r; ++y)
            for (let x = cx - r; x <= cx + r; ++x)
              if ((y === cy - r || y === cy + r || x === cx - r || x === cx + r) && !g.blocked(x, y))
                return g.node(x, y);
        return -1;
      },
    };
    return g;
  }

  // PathSearch: begin(start, goal), then step(budget) until status isn't "running".
  function makeSearch(g) {
    let cost, from, slot, open, start = 0, goal = 0, expansions = 0, status = "nopath";
    const CLOSED = -2, NOT_OPEN = -1;
    // Ties go to the deeper node (higher cost so far), then the lower node number.
    const before = (a, b) => a.priority !== b.priority ? a.priority < b.priority
      : cost[a.node] !== cost[b.node] ? cost[a.node] > cost[b.node] : a.node < b.node;
    const place = (i, e) => { open[i] = e; slot[e.node] = i; };
    function siftUp(i) {
      const e = open[i];
      while (i > 0) {
        const parent = (i - 1) >> 1;
        if (!before(e, open[parent])) break;
        place(i, open[parent]); i = parent;
      }
      place(i, e);
    }
    function popTop() {
      const top = open[0].node, last = open.pop();
      let i = 0;
      for (;;) {
        let child = 2 * i + 1;
        if (child >= open.length) break;
        if (child + 1 < open.length && before(open[child + 1], open[child])) ++child;
        if (!before(open[child], last)) break;
        place(i, open[child]); i = child;
      }
      if (open.length > 0) place(i, last);
      return top;
    }
    const s = {
      begin(a, b) {
        const n = g.nodeCount();
        cost = new Int32Array(n).fill(-1); from = new Int32Array(n); slot = new Int32Array(n).fill(NOT_OPEN);
        open = []; start = a; goal = b; expansions = 0; status = "running";
        cost[a] = 0; from[a] = a;
        open.push({ priority: g.estimate(a, b), node: a }); slot[a] = 0;
      },
      step(budget) {
        while (status === "running" && budget-- > 0) {
          if (open.length === 0) { status = "nopath"; break; }
          const current = popTop();
          slot[current] = CLOSED;
          ++expansions;
          if (current === goal) { status = "found"; break; }
          const nexts = [];
          g.neighbours(current, (next, stepCost) => nexts.push([next, cost[current] + stepCost]));
          for (const [next, c] of nexts) {
            const seen = cost[next] >= 0;
            if (seen && (slot[next] === CLOSED || c >= cost[next])) continue;
            cost[next] = c; from[next] = current;
            const priority = c + g.estimate(next, goal);
            if (seen && slot[next] !== NOT_OPEN) { open[slot[next]].priority = priority; siftUp(slot[next]); }
            else { open.push({ priority, node: next }); siftUp(open.length - 1); }
          }
        }
        return status;
      },
      status: () => status, start: () => start, goal: () => goal, expansions: () => expansions,
      from: n => from[n], cost: () => cost[goal],
      // The cells the search has looked at (for drawing): closed, or still open.
      closed: n => slot && slot[n] === CLOSED,
    };
    return s;
  }

  // StringPull: begin(search) after "found", then step(budget) until it returns true.
  function makePull(g) {
    let search, ring, kept, anchor, last, done = true, dropped, out;
    const keep = n => { ring[kept % MAX_PATH_POINTS] = n; if (++kept > MAX_PATH_POINTS) dropped = true; };
    function finish() {
      const n = Math.min(kept, MAX_PATH_POINTS);
      out.nodes = [];
      for (let i = 0; i < n; ++i) out.nodes.push(ring[(kept - 1 - i) % MAX_PATH_POINTS]);
      out.truncated = dropped;
    }
    return {
      begin(s, points) {
        search = s; out = points; ring = new Array(MAX_PATH_POINTS); kept = 0; dropped = false;
        anchor = s.goal(); last = s.from(anchor); done = anchor === s.start();
        keep(anchor);
        if (done) finish();
      },
      // Returns [done, units spent].
      step(budget) {
        let spent = 0;
        while (!done && budget > 0) {
          if (last === search.start()) { done = true; finish(); break; }
          const next = search.from(last);
          const [isOpen, cells] = g.lineOpen(anchor, next);
          if (!isOpen) { keep(last); anchor = last; }
          last = next;
          budget -= cells + 1; spent += cells + 1;
        }
        return [done, spent];
      },
    };
  }

  // NavigationQueue: submit(request, start, goal) with request = {}, then process(budget) once a
  // frame; it returns the units spent. A request's state: "waiting", "found" (with points.nodes and
  // the goal searched for) or "nopath".
  function makeQueue(g) {
    const search = makeSearch(g), pull = makePull(g), queue = [];
    let active = false;
    function startFront() {
      const r = queue[0];
      const start = g.nearestOpen(r.start, SNAP_RADIUS), goal = g.nearestOpen(r.goal, SNAP_RADIUS);
      if (start < 0 || goal < 0) { r.expansions = 0; queue.shift(); r.state = "nopath"; return false; }
      r.goal = goal; active = true;
      search.begin(start, goal);
      return true;
    }
    function finishFront(state) {
      const r = queue.shift();
      r.expansions = search.expansions(); r.state = state; active = false;
    }
    return {
      search,
      submit(r, start, goal) {
        r.start = start; r.goal = goal; r.state = "waiting"; r.points = { nodes: [], truncated: false };
        queue.push(r);
      },
      process(budget) {
        const given = budget;
        while (queue.length && budget > 0) {
          if (!active && !startFront()) continue;
          if (search.status() === "running") {
            const before = search.expansions();
            search.step(budget);
            budget -= search.expansions() - before;
            if (search.status() === "running") break;
            if (search.status() === "nopath") { finishFront("nopath"); continue; }
            pull.begin(search, queue[0].points);
          }
          const [done, spent] = pull.step(budget);
          budget -= spent;
          if (done) finishFront("found");
        }
        return given - budget;
      },
      idle: () => queue.length === 0,
      front: () => queue[0],
    };
  }

  // A grid from rows of text, '#' blocked (as the engine's tests write them).
  function gridFromText(rows) {
    const g = makeGrid(rows[0].length, rows.length);
    rows.forEach((row, y) => { for (let x = 0; x < row.length; ++x) g.setBlocked(x, y, row[x] === "#"); });
    return g;
  }

  const api = { STRAIGHT, DIAGONAL, MAX_PATH_POINTS, makeGrid, makeSearch, makePull, makeQueue, gridFromText };

  if (typeof module !== "undefined" && typeof window === "undefined") { module.exports = api; return; }

  // In a page: a widget that loaded this file left its start functions in dswNavigation.waiting
  // (withNavigation() in door-too-narrow.js and ten-enemies.js).
  const nav = window.dswNavigation = Object.assign(window.dswNavigation || {}, api, { ready: true });
  for (const fn of nav.waiting || []) fn(nav);
  nav.waiting = [];
})();
