// Crowded 3D lines (onboarding chapter 8): the 3D picture drawn a line at a time into a 48-line
// cache that the screen empties one line per line time. A band of quads stacked over the same
// lines (as in examples/course/08-3d) makes each of its lines take longer to draw than the screen
// takes to show one; the cache drains through the band, and once it's empty the lines below come
// out late. A short band gets through on what the cache had saved up, and a tall one doesn't.
//
// From GBATEK ("DS 3D Status", "DS 3D Overview", "DS Video Stuff"): rendering starts at line 214,
// 49 line times before the screen's line 0, into a cache of 48 lines; a line time is 355 dots of
// 6 cycles at 33.51 MHz, 2130 cycles. What a line costs to draw isn't documented: the costs below
// are placeholders until the example's measurement replaces them (data-polygon-cycles,
// data-pixel-cycles), and so is what a late line looks like (here it's hatched).
//
//     <div data-widget="line-cache" data-polygon-cycles="24" data-pixel-cycles="1"></div>

(function () {
  "use strict";

  const W = 256, H = 192, GRAPH = 72, CACHE = 48, LEAD = 49, LINE = 2130;

  dsw.define("line-cache", (host, options) => {
    const { h } = dsw;
    const polygonCycles = Number(options.polygonCycles) || 24, pixelCycles = Number(options.pixelCycles) || 1;
    const measured = Boolean(options.polygonCycles);
    let quads = 4, height = 48, width = 256;
    const caption = h("p", { "aria-live": "off" });

    // One line's drawing time: a fixed part, the ball where it crosses, and every quad of the band.
    function cost(y, top, bottom) {
      let c = 200; // the line's own work (placeholder)
      const dy = y - 70;
      if (Math.abs(dy) < 40) c += 4 * polygonCycles + 2 * Math.sqrt(1600 - dy * dy) * pixelCycles; // about 4 of its polygons
      if (y >= top && y < bottom) c += quads * (polygonCycles + width * pixelCycles);
      return c;
    }

    // When each line is ready, and how many lines the cache holds when the screen takes each.
    function simulate() {
      const top = Math.max(0, 120 - height / 2), bottom = Math.min(H, top + height);
      const late = [], ahead = [], finished = [];
      let done = -LEAD * LINE; // when the previous line was finished; line 0 is shown at time 0
      for (let y = 0; y < H; y++) {
        const start = Math.max(done, (y - CACHE) * LINE); // the cache is full: wait for room
        done = start + cost(y, top, bottom);
        finished.push(done);
        late.push(done > y * LINE);
      }
      // Lines ready ahead of the screen when line y is shown (0 when it's late).
      for (let y = 0; y < H; y++) {
        let n = 0;
        // Past line 191 the cache would hold the blank lines of V-blank: count them as ready.
        while (n < CACHE && (y + n >= H || finished[y + n] <= y * LINE)) n++;
        ahead.push(n);
      }
      return { top, bottom, late, ahead };
    }

    const canvas = dsw.pixelCanvas({ width: W + 8 + GRAPH, height: H, maxScale: 2, label: "The 3D picture drawn line by line through a 48-line cache",
      draw(ctx) {
        const { top, bottom, late, ahead } = simulate();
        const bad = dsw.colour(host, "--dsw-bad") || "#e0457b", ok = dsw.colour(host, "--dsw-series-1") || "#4b8fe0";
        ctx.fillStyle = "#151a2a"; ctx.fillRect(0, 0, W, H);
        // The ball, then the band (its newest quad is the one seen).
        const g = ctx.createRadialGradient(116, 58, 4, 128, 70, 40);
        g.addColorStop(0, "#f4c6dc"); g.addColorStop(1, "#a8436f");
        ctx.fillStyle = g; ctx.beginPath(); ctx.arc(128, 70, 40, 0, 2 * Math.PI); ctx.fill();
        if (quads > 0) { ctx.fillStyle = "#56c2a6"; ctx.fillRect((W - width) / 2, top, width, bottom - top); }
        // Late lines: hatched, because what the DS shows there hasn't been measured.
        let lateLines = 0, firstLate = -1;
        for (let y = 0; y < H; y++) {
          if (!late[y]) continue;
          lateLines++; if (firstLate < 0) firstLate = y;
          for (let x = 0; x < W; x += 8) { ctx.fillStyle = bad; ctx.fillRect(x + (y % 8), y, 3, 1); }
        }
        // The graph: lines the cache holds ready as each line is shown, the cache's 48 at the right.
        ctx.fillStyle = dsw.colour(host, "--dsw-panel") || "#eee"; ctx.fillRect(W, 0, 8 + GRAPH, H);
        for (let y = 0; y < H; y++) {
          ctx.fillStyle = late[y] ? bad : ok;
          ctx.fillRect(W + 8, y, late[y] ? GRAPH : Math.max(1, ahead[y] / CACHE * GRAPH), 1);
        }
        const fewest = Math.min(...ahead);
        caption.textContent = lateLines
          ? `The cache ran dry at line ${firstLate}, so ${lateLines} line${lateLines === 1 ? " was" : "s were"} not ready when the screen needed ${lateLines === 1 ? "it" : "them"} (hatched).`
          : `Every line was ready in time. At the tightest moment the cache held ${fewest} line${fewest === 1 ? "" : "s"} ahead of the screen.`;
      } });

    host.append(
      h("p", { class: "dsw-title", text: "Crowded 3D lines" }),
      h("div", { class: "dsw-row" },
        dsw.slider({ label: "Quads in the band", min: 0, max: 40, value: quads, onInput: v => { quads = v; canvas.redraw(); } }),
        dsw.slider({ label: "Band height", min: 8, max: 192, step: 8, value: height, format: v => v + " lines", onInput: v => { height = v; canvas.redraw(); } })),
      dsw.choice({ label: "Width", value: width, options: [64, 128, 256].map(v => ({ value: v, label: v + " px" })),
        onChange: v => { width = Number(v); canvas.redraw(); } }),
      canvas,
      dsw.legend([
        { label: "lines ready ahead of the screen (48 at most)", swatch: "var(--dsw-series-1)" },
        { label: "a late line", swatch: "var(--dsw-bad)" },
      ]),
      h("p", { class: "dsw-small", text: measured
        ? "Costs measured on a DSi with examples/course/08-3d."
        : "A model: the cache and the line time are GBATEK's, but a polygon's cost per line isn't documented, so the costs here are placeholders until measured on a DSi." }),
      caption);
  });
})();
