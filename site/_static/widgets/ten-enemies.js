// Ten enemies at once (the navigation guide, site/guides/navigation.md): a region's
// expansionsPerFrame. Ten enemies ask for a path on the same frame; the region's queue serves
// them in order, spending at most the budget each frame (the engine's queue, search and string
// pulling: navigation-search.js). A low budget leaves the last enemies standing for frames; a
// high one finds every path at once but puts the work in one frame, and with the rest of the
// game that frame runs past 16.7 ms.
//
//     <div data-widget="ten-enemies"></div>
//
// A unit costs 4.7 us, the average measured in melonDS on the showcase's chase replay
// (site/internals/physics.md; docs/archive/architecture.md, "Navigation"); "the rest of the game" is an example figure.

(function () {
  "use strict";
  const SRC = document.currentScript.src;

  // Loads navigation-search.js once, then calls fn(api).
  function withNavigation(fn) {
    const nav = window.dswNavigation = window.dswNavigation || { waiting: [] };
    if (nav.ready) return fn(nav);
    nav.waiting.push(fn);
    if (nav.requested) return;
    nav.requested = true;
    const s = document.createElement("script");
    s.src = new URL("navigation-search.js", SRC).href;
    document.head.appendChild(s);
  }

  const MAP = [
    "################################",
    "#..............#...............#",
    "#..............#...............#",
    "#..#######.....#.....#######...#",
    "#........#.....#.....#.........#",
    "#........#...........#.........#",
    "#........#...........#.........#",
    "#..#######...#####...#####.....#",
    "#............#...#.............#",
    "#............#...#.............#",
    "#######......#...#......########",
    "#............#...#.............#",
    "#............#...#.............#",
    "#..#######...#####...#######...#",
    "#........#...........#.........#",
    "#........#...........#.........#",
    "#........#.....#.....#.........#",
    "#..#######.....#.....#######...#",
    "#..............#...............#",
    "#..............#...............#",
    "#..............#...............#",
    "#..............#...............#",
    "#..............#...............#",
    "################################"];
  const ENEMIES = [[2, 1], [5, 2], [2, 5], [6, 8], [3, 11], [7, 12], [2, 15], [5, 18], [2, 21], [7, 22]];
  const PLAYER = [29, 11];
  const PX = 8, SPEED = 0.75;                   // canvas pixels a cell; pixels a frame (45 a second)
  const UNIT_US = 4.7, REST_MS = 13, FRAME_MS = 16.7, SCALE_MS = 25;
  const BUDGETS = [16, 50, 200, 600, 2000];

  dsw.define("ten-enemies", host => {
    const { h } = dsw;
    let nav = null, grid = null, queue = null, enemies = [], frame = 0, worst = 0, worstFrame = 0;
    let budget = 200, slow = false, last = 0;
    const caption = h("p", { "aria-live": "polite" });
    const frameText = h("p", { "aria-live": "off" });
    const restBar = h("span", { style: "display:block;height:100%;background:var(--dsw-muted);opacity:0.45" });
    const navBar = h("span", { style: "display:block;height:100%;background:var(--dsw-series-1)" });
    const limit = h("span", { style: `position:absolute;top:-3px;bottom:-3px;width:2px;left:${100 * FRAME_MS / SCALE_MS}%;background:var(--dsw-ink)` });
    const bar = h("div", { role: "img", "aria-label": "This frame's time: the rest of the game, then navigation, against 16.7 ms",
      style: "position:relative;display:flex;height:14px;margin:0.5rem 0 0.2rem;border:1px solid var(--dsw-line)" }, restBar, navBar, limit);

    const centre = n => [(grid.nodeX(n) + 0.5) * PX, (grid.nodeY(n) + 0.5) * PX];

    function start() {
      grid = nav.gridFromText(MAP);
      queue = nav.makeQueue(grid);
      frame = 0; worst = 0; worstFrame = 0;
      enemies = ENEMIES.map(([x, y]) => {
        const e = { request: {}, at: [(x + 0.5) * PX, (y + 0.5) * PX], next: 0, setOff: -1 };
        queue.submit(e.request, grid.node(x, y), grid.node(PLAYER[0], PLAYER[1]));
        return e;
      });
      caption.textContent = "";
      step();
    }

    // One game frame: the queue's work, then everyone with a path walks.
    function step() {
      const working = !queue.idle();
      const units = working ? queue.process(budget) : 0;
      frame++;
      if (units > worst) { worst = units; worstFrame = frame; }
      for (const e of enemies) {
        if (e.request.state === "found" && e.setOff < 0) e.setOff = frame;
        if (e.setOff < 0 || e.next >= e.request.points.nodes.length) continue;
        const [tx, ty] = centre(e.request.points.nodes[e.next]);
        const dx = tx - e.at[0], dy = ty - e.at[1], d = Math.hypot(dx, dy);
        if (d <= SPEED) { e.at = [tx, ty]; e.next++; }
        else e.at = [e.at[0] + dx / d * SPEED, e.at[1] + dy / d * SPEED];
      }
      const navMs = units * UNIT_US / 1000, total = REST_MS + navMs;
      restBar.style.width = 100 * REST_MS / SCALE_MS + "%";
      navBar.style.width = 100 * Math.min(navMs, SCALE_MS - REST_MS) / SCALE_MS + "%";
      if (working || frame === 1)
        frameText.textContent = `Frame ${frame}: navigation ${units} units, ${navMs.toFixed(2)} ms; the frame ${total.toFixed(1)} of 16.7 ms` +
          (total > FRAME_MS ? ". Over: the screen shows the last picture again." : ".");
      if (working && queue.idle()) {
        const lastOff = Math.max(...enemies.map(e => e.setOff)), worstMs = worst * UNIT_US / 1000;
        caption.textContent = `The last enemy set off on frame ${lastOff}, ${((lastOff - 1) / 60).toFixed(2)} s after they all asked. ` +
          `The busiest frame (${worstFrame}) spent ${worst} units, ${worstMs.toFixed(1)} ms` +
          (REST_MS + worstMs > FRAME_MS ? `, which with the rest of the game ran past 16.7 ms.` : `, and stayed inside 16.7 ms.`);
      }
      canvas.redraw();
    }

    const canvas = dsw.pixelCanvas({ width: 32 * PX, height: 24 * PX, maxScale: 3,
      label: "A walled map: ten enemies on the left set off toward the player on the right",
      draw(ctx) {
        const c = name => dsw.colour(host, name);
        ctx.fillStyle = c("--dsw-surface"); ctx.fillRect(0, 0, 32 * PX, 24 * PX);
        if (!grid) return;
        const searching = queue.front() && queue.search.status() === "running";
        for (let y = 0; y < 24; y++)
          for (let x = 0; x < 32; x++) {
            if (MAP[y][x] === "#") { ctx.fillStyle = c("--dsw-ink"); ctx.fillRect(x * PX, y * PX, PX, PX); }
            else if (searching && queue.search.closed(grid.node(x, y))) {
              ctx.fillStyle = c("--dsw-series-1"); ctx.globalAlpha = 0.25;
              ctx.fillRect(x * PX, y * PX, PX, PX); ctx.globalAlpha = 1;
            }
          }
        ctx.fillStyle = c("--dsw-series-4");
        ctx.beginPath(); ctx.arc((PLAYER[0] + 0.5) * PX, (PLAYER[1] + 0.5) * PX, 3.5, 0, 2 * Math.PI); ctx.fill();
        for (const e of enemies) { // waiting: a ring; on its way: a disc
          ctx.beginPath(); ctx.arc(e.at[0], e.at[1], 3.5, 0, 2 * Math.PI);
          if (e.setOff < 0) { ctx.strokeStyle = c("--dsw-series-7"); ctx.lineWidth = 1.5; ctx.stroke(); }
          else { ctx.fillStyle = c("--dsw-series-7"); ctx.fill(); }
        }
      } });

    function tick(now) {
      if (grid && host.isConnected && now - last >= (slow ? 4000 / 60 : 1000 / 60) - 1) { last = now; step(); }
      requestAnimationFrame(tick);
    }

    host.append(
      h("p", { class: "dsw-title", text: "Ten enemies at once" }),
      dsw.choice({ label: "expansionsPerFrame", value: String(budget),
        options: BUDGETS.map(b => ({ value: String(b), label: String(b) })),
        onChange: v => { budget = Number(v); start(); } }),
      h("div", { class: "dsw-row" },
        h("button", { type: "button", text: "Set off again", onclick: () => start() }),
        dsw.toggle({ label: "A quarter of the speed", onChange: v => { slow = v; } })),
      canvas,
      dsw.legend([
        { label: "Enemy waiting for its path", swatch: null },
        { label: "Enemy on its way", swatch: "var(--dsw-series-7)" },
        { label: "Player", swatch: "var(--dsw-series-4)" },
        { label: "Cells searched now", swatch: "var(--dsw-series-1)" }]),
      bar,
      h("div", { class: "dsw-legend" },
        h("span", {}, h("i", { "--swatch": "var(--dsw-muted)" }), `The rest of the game (${REST_MS} ms, an example)`),
        h("span", {}, h("i", { "--swatch": "var(--dsw-series-1)" }), `Navigation (${UNIT_US} µs a unit)`),
        h("span", {}, h("i", { "--swatch": "var(--dsw-ink)" }), "16.7 ms, one frame")),
      frameText,
      caption);
    dsw.onTheme(() => canvas.redraw());
    withNavigation(api => { nav = api; start(); requestAnimationFrame(tick); });
  });
})();
