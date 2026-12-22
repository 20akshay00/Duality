// A door too narrow (the navigation guide, site/guides/navigation.md): a NavigationRegion3D's
// agentRadius, seen from above. Two rooms joined by a 1 m doorway, with a wider gap at the far
// end. The reader drags the radius: cells nearer a wall than the radius close (as the bake's
// "no wall within agentRadius" test closes them), and the enemy's path, found with the engine's
// own search (navigation-search.js), follows what is left. Its body keeps a 0.3 m radius, so a
// radius below that puts the path closer to a wall than the body can go (marked where it
// happens), and one well above it shuts the doorway and sends the enemy the long way round, or
// nowhere.
//
//     <div data-widget="door-too-narrow"></div>
//
// The test is a top-down model of the bake's (a distance from the cell's middle to the walls in
// plan; the bake uses a capsule over the floor), on a 0.25 m grid like the look test's.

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

  const CELL = 0.25, COLUMNS = 32, ROWS = 24, PX = 8; // 8 x 6 m, 8 canvas pixels a cell
  const BODY = 0.3;                                     // the enemy's body radius, in metres
  // Walls as rectangles [x0, y0, x1, y1] in metres: the room's outline, and the wall between the
  // rooms with a 1 m doorway (y 2.5 to 3.5) and a 1.5 m gap at the top (y 0.25 to 1.75).
  const WALLS = [[0, 0, 8, 0.25], [0, 5.75, 8, 6], [0, 0, 0.25, 6], [7.75, 0, 8, 6],
                 [3.75, 1.75, 4.25, 2.5], [3.75, 3.5, 4.25, 5.75]];
  const ENEMY = [1.5, 5], PLAYER = [6.5, 5];

  function wallDistance(x, y) {
    let best = Infinity;
    for (const [x0, y0, x1, y1] of WALLS) {
      const dx = Math.max(x0 - x, 0, x - x1), dy = Math.max(y0 - y, 0, y - y1);
      best = Math.min(best, Math.hypot(dx, dy));
    }
    return best;
  }
  const inWall = (cx, cy) => wallDistance((cx + 0.5) * CELL, (cy + 0.5) * CELL) === 0;

  // The path for a radius: the grid, the world points from the enemy on, its length, and the
  // closest it comes to a wall (with where).
  function pathFor(nav, radius) {
    const g = nav.makeGrid(COLUMNS, ROWS);
    for (let y = 0; y < ROWS; y++)
      for (let x = 0; x < COLUMNS; x++) {
        const d = wallDistance((x + 0.5) * CELL, (y + 0.5) * CELL);
        g.setBlocked(x, y, d === 0 || d < radius);
      }
    const q = nav.makeQueue(g), r = {};
    const cellOf = ([x, y]) => g.node(Math.floor(x / CELL), Math.floor(y / CELL));
    q.submit(r, cellOf(ENEMY), cellOf(PLAYER));
    while (!q.idle()) q.process(100000);
    if (r.state !== "found") return { grid: g, points: null };
    const points = [ENEMY].concat(r.points.nodes.map(n => [(g.nodeX(n) + 0.5) * CELL, (g.nodeY(n) + 0.5) * CELL]));
    let length = 0, closest = Infinity, at = null;
    for (let i = 1; i < points.length; i++) {
      const [ax, ay] = points[i - 1], [bx, by] = points[i], seg = Math.hypot(bx - ax, by - ay);
      length += seg;
      for (let s = 0; s <= seg; s += 0.02) {
        const x = ax + (bx - ax) * s / seg, y = ay + (by - ay) * s / seg, d = wallDistance(x, y);
        if (d < closest) { closest = d; at = [x, y]; }
      }
    }
    return { grid: g, points, length, closest, at };
  }

  dsw.define("door-too-narrow", host => {
    const { h } = dsw;
    let radius = BODY, nav = null, result = null, doorLength = 0;
    const caption = h("p", { "aria-live": "polite" });
    const px = m => m / CELL * PX;

    const canvas = dsw.pixelCanvas({ width: COLUMNS * PX, height: ROWS * PX, maxScale: 3,
      label: "Two rooms from above, the doorway between them, and the enemy's path",
      draw(ctx) {
        const c = name => dsw.colour(host, name);
        ctx.fillStyle = c("--dsw-surface"); ctx.fillRect(0, 0, COLUMNS * PX, ROWS * PX);
        if (!result) return;
        const g = result.grid;
        for (let y = 0; y < ROWS; y++)
          for (let x = 0; x < COLUMNS; x++) {
            if (inWall(x, y)) { ctx.fillStyle = c("--dsw-ink"); ctx.fillRect(x * PX, y * PX, PX, PX); }
            else if (g.blocked(x, y)) { // closed by the radius: hatched
              ctx.fillStyle = c("--dsw-series-2"); ctx.globalAlpha = 0.35;
              ctx.fillRect(x * PX, y * PX, PX, PX); ctx.globalAlpha = 1;
              ctx.fillRect(x * PX + PX - 2, y * PX, 2, 2); ctx.fillRect(x * PX, y * PX + PX - 2, 2, 2);
            }
          }
        // The enemy and the player.
        const dot = ([x, y], colour, r) => { ctx.fillStyle = colour; ctx.beginPath(); ctx.arc(px(x), px(y), r, 0, 2 * Math.PI); ctx.fill(); };
        if (result.points) {
          ctx.strokeStyle = c("--dsw-series-1"); ctx.lineWidth = 2; ctx.beginPath();
          result.points.forEach(([x, y], i) => i ? ctx.lineTo(px(x), px(y)) : ctx.moveTo(px(x), px(y)));
          ctx.stroke();
          if (result.closest < BODY - 0.01) { // the body where it runs into the wall
            ctx.strokeStyle = c("--dsw-bad"); ctx.lineWidth = 2; ctx.beginPath();
            ctx.arc(px(result.at[0]), px(result.at[1]), px(BODY), 0, 2 * Math.PI); ctx.stroke();
          }
        }
        dot(PLAYER, c("--dsw-series-4"), px(BODY));
        dot(ENEMY, c("--dsw-series-7"), px(BODY));
      } });

    function update() {
      if (!nav) return;
      result = pathFor(nav, radius);
      const r = result, m = v => v.toFixed(2) + " m";
      if (!r.points)
        caption.textContent = `With a ${m(radius)} radius no open cells join the two rooms. The agent emits noPath and the enemy stands still.`;
      else if (r.length > doorLength + 0.5)
        caption.textContent = `The doorway's cells are closed, though the ${m(2 * BODY)} wide body would fit through the 1 m door. ` +
          `The enemy goes the long way round, through the gap at the top: ${r.length.toFixed(1)} m instead of ${doorLength.toFixed(1)} m.`;
      else if (r.closest < BODY - 0.01)
        caption.textContent = `The path passes ${m(r.closest)} from a wall, closer than the body's ${m(BODY)} radius. ` +
          `Where the red circle is, the body runs into the wall instead of following the path, and slides along it.`;
      else
        caption.textContent = `The path keeps at least ${m(r.closest)} from the walls, and the ${m(BODY)} body follows it through the doorway.`;
      canvas.redraw();
    }

    host.append(
      h("p", { class: "dsw-title", text: "A door too narrow" }),
      dsw.slider({ label: "agentRadius", min: 0, max: 0.8, step: 0.05, value: radius, format: v => v.toFixed(2) + " m",
        onInput: v => { radius = v; update(); } }),
      canvas,
      dsw.legend([
        { label: "Enemy (body radius 0.3 m)", swatch: "var(--dsw-series-7)" },
        { label: "Player", swatch: "var(--dsw-series-4)" },
        { label: "Path", swatch: "var(--dsw-series-1)" },
        { label: "Cells closed by the radius", swatch: "var(--dsw-series-2)" }]),
      caption);
    dsw.onTheme(() => canvas.redraw());
    withNavigation(api => { nav = api; doorLength = pathFor(nav, BODY).length; update(); });
  });
})();
