// What memory costs (onboarding chapter 1). The same loop, reading every 32-bit value of a block
// of data a number of times, with the data in DTCM or in main RAM, as ARM9 cycles on a log
// scale. A model from GBATEK's timings ("DS Memory Timings"), not a measurement:
//   - DTCM, or a value already in the data cache: 1 cycle;
//   - a cache miss: the 32-byte line is loaded from main RAM, 23 bus cycles = 46 ARM9 cycles;
//   - the data cache (4 KB) is taken to hold the last 4 KB read (the real one has its own rules
//     for which lines it keeps).
// Only the reads are counted, not the loop's own instructions.
//
//     <div data-widget="memory-speed"></div>

(function () {
  "use strict";
  const KB = 1024, LINE = 32, CACHE = 4 * KB, DTCM = 16 * KB, MISS = 46, HIT = 1;
  const FRAME = 1120380;

  // The cycles for `passes` passes over `bytes` of data.
  function cycles(where, order, bytes, passes) {
    const reads = bytes / 4 * passes, lines = bytes / LINE;
    if (where === "dtcm") return reads * HIT;
    const fits = bytes <= CACHE;
    let misses;
    if (order === "inOrder")
      misses = fits ? lines : lines * passes;             // one miss per line, every pass unless it fits
    else
      misses = fits ? lines : reads;                       // every read in a line the cache no longer has
    return misses * MISS + (reads - misses) * HIT;
  }

  dsw.define("memory-speed", host => {
    const { h } = dsw;
    let bytes = 4 * KB, passes = 10;

    const rows = [
      { where: "dtcm", order: "inOrder", label: "DTCM", swatch: "--dsw-series-3" },
      { where: "main", order: "inOrder", label: "Main RAM, in order", swatch: "--dsw-series-1" },
      { where: "main", order: "jumping", label: "Main RAM, jumping", swatch: "--dsw-series-2" },
    ];
    const chart = h("div", { class: "dsw-memspeed", role: "group", "aria-label": "Cycles for each place" });
    const note = h("p", { class: "dsw-small", "aria-live": "polite" });

    function update() {
      chart.textContent = "";
      const values = rows.map(r => (r.where === "dtcm" && bytes > DTCM) ? null : cycles(r.where, r.order, bytes, passes));
      const max = Math.max(...values.filter(v => v !== null));
      const top = Math.pow(10, Math.ceil(Math.log10(Math.max(max, 10)))); // the scale's right end
      const reads = bytes / 4 * passes;
      rows.forEach((r, i) => {
        const v = values[i];
        const width = v === null ? 0 : Math.max(1, Math.log10(Math.max(v, 1)) / Math.log10(top) * 100);
        const text = v === null
          ? "doesn't fit, DTCM is only 16 KB"
          : Math.round(v).toLocaleString("en-US") + " cycles, " + (v / reads).toFixed(1) + " a read, " +
            (v / FRAME * 100).toFixed(v / FRAME < 0.1 ? 2 : 0) + " % of a frame";
        chart.append(h("div", { class: "dsw-memspeed-row" },
          h("span", { class: "dsw-memspeed-label" }, h("i", { "--swatch": "var(" + r.swatch + ")" }), r.label),
          h("span", { class: "dsw-memspeed-track" },
            h("span", { class: "dsw-memspeed-bar", style: "width:" + width + "%", "--swatch": "var(" + r.swatch + ")" })),
          h("span", { class: "dsw-memspeed-value", text })));
      });
      chart.append(h("div", { class: "dsw-memspeed-row dsw-small" }, h("span"),
        h("span", { class: "dsw-memspeed-scale" }, h("span", { text: "1" }), h("span", { text: top.toLocaleString("en-US") + " cycles" })),
        h("span")));
      note.textContent = bytes <= CACHE
        ? "The data fits in the 4 KB data cache, so after the first pass every read from main RAM comes from the cache and costs one cycle."
        : "The data is larger than the 4 KB data cache, so each pass has to load it from main RAM all over again.";
    }

    const size = dsw.choice({ label: "Data", value: bytes, options: [1, 4, 16, 64].map(k =>
      ({ value: k * KB, label: k + " KB" })), onChange: v => { bytes = Number(v); update(); } });
    const times = dsw.choice({ label: "Passes", value: passes, options: [1, 10, 60].map(n =>
      ({ value: n, label: String(n) })), onChange: v => { passes = Number(v); update(); } });

    host.append(h("p", { class: "dsw-title", text: "What it costs to read a block of data" }),
      h("div", { class: "dsw-row" }, size, times), chart, note);
    update();
  });
})();
