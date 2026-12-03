// Moving a layer (onboarding chapter 4): a rotating background layer's 512 x 512 map on the left,
// with the screen's outline on it, and on the right what the screen shows. The sliders move, turn
// and scale the layer; underneath are the six registers that do it (BG2PA..PD, BG2X, BG2Y), the
// only things that change. The screen is drawn from those integers exactly as the hardware reads
// them: screen pixel (x, y) shows map pixel ((X + PA x + PB y) >> 8, (Y + PC x + PD y) >> 8).
// Numbers: site/onboarding/numbers.md, "Backgrounds".
//
//     <div data-widget="bg-scroll"></div>

(function () {
  "use strict";

  const MAP = 512, W = 256, H = 192;

  // A top-down island, so turning is easy to follow: water, sand, grass, two roads, trees, a house.
  function mapPixel(x, y) {
    const dx = x - 256, dy = y - 256, r = Math.hypot(dx, dy) + 14 * Math.sin(Math.atan2(dy, dx) * 5);
    if (r > 230) return ((x >> 3) + (y >> 3)) % 7 === 0 && (x & 7) < 4 && (y & 7) === 3 ? 0x6aa8e0 : 0x2f6fb8;
    if (r > 214) return 0xe8d79a;
    if (Math.abs(dx) < 10 || Math.abs(dy) < 10) return Math.abs(dx) < 2 || Math.abs(dy) < 2 ? 0xf0e6c0 : 0xb8a888;
    if (x >= 290 && x < 340 && y >= 170 && y < 220) {                    // the house, roof to the north
      if (y < 190) return (y - 170) * 2 > Math.abs(x - 315) ? 0xc0442e : 0x5fae4a;
      return x >= 310 && x < 320 && y >= 205 ? 0x5a3a18 : 0xf2eee2;
    }
    const tx = ((x + 16) & 31) - 16, ty = ((y + 16) & 31) - 16;           // trees on a grid
    if ((x >> 5) % 3 !== 1 && tx * tx + ty * ty < 64) return tx + ty < -4 ? 0x5ac04a : 0x2e7d32;
    return (x * 7 + y * 13) % 17 ? 0x5fae4a : 0x55a040;
  }

  let mapCache = null;
  function mapPixels() {
    if (mapCache) return mapCache;
    mapCache = new Uint32Array(MAP * MAP);
    for (let y = 0; y < MAP; y++) for (let x = 0; x < MAP; x++) mapCache[y * MAP + x] = mapPixel(x, y);
    return mapCache;
  }

  // The registers for a layer turned by `degrees` and scaled by `scale` about the screen's middle,
  // with map point (cx, cy) shown there. 8.8 fixed point for PA..PD, 20.8 for X and Y.
  function registers(cx, cy, degrees, scale) {
    const t = degrees * Math.PI / 180, c = Math.cos(t) / scale, s = Math.sin(t) / scale;
    const pa = Math.round(c * 256), pb = Math.round(s * 256), pc = Math.round(-s * 256), pd = Math.round(c * 256);
    const x = Math.round(cx * 256 - pa * 128 - pb * 96), y = Math.round(cy * 256 - pc * 128 - pd * 96);
    return { pa, pb, pc, pd, x, y };
  }
  function mapPoint(reg, sx, sy) { return [(reg.x + reg.pa * sx + reg.pb * sy) / 256, (reg.y + reg.pc * sx + reg.pd * sy) / 256]; }

  dsw.define("bg-scroll", host => {
    const { h } = dsw;
    const state = { cx: 200, cy: 260, degrees: 0, scale: 1, wrap: false };
    let reg = registers(200, 260, 0, 1);

    const overview = h("canvas", { class: "dsw-bgs-map", width: MAP, height: MAP, role: "img",
      "aria-label": "The layer's whole map, with the part the screen shows outlined" });
    const screen = dsw.pixelCanvas({ width: W, height: H, maxScale: 2, label: "What the screen shows", draw: drawScreen });
    const regs = h("pre", { class: "dsw-bgs-regs", "aria-live": "polite" });

    function drawOverview() {
      const ctx = overview.getContext("2d");
      const img = ctx.createImageData(MAP, MAP), d = img.data, px = mapPixels();
      for (let i = 0; i < px.length; i++) { d[i * 4] = px[i] >> 16; d[i * 4 + 1] = px[i] >> 8 & 255; d[i * 4 + 2] = px[i] & 255; d[i * 4 + 3] = 255; }
      ctx.putImageData(img, 0, 0);
      const corners = [[0, 0], [W, 0], [W, H], [0, H]].map(([x, y]) => mapPoint(reg, x, y));
      ctx.lineWidth = 4;
      ctx.strokeStyle = "#ffffff";
      ctx.beginPath();
      corners.forEach(([x, y], i) => (i ? ctx.lineTo(x, y) : ctx.moveTo(x, y)));
      ctx.closePath();
      ctx.stroke();
      ctx.lineWidth = 2;
      ctx.strokeStyle = "#e0483a";
      ctx.stroke();
      const [tx, ty] = corners[0]; // the screen's top-left corner
      ctx.fillStyle = "#e0483a";
      ctx.beginPath(); ctx.arc(tx, ty, 6, 0, 2 * Math.PI); ctx.fill();
    }

    function drawScreen(ctx) {
      const img = ctx.createImageData(W, H), d = img.data, px = mapPixels();
      const backdrop = 0x1c2233;
      for (let sy = 0; sy < H; sy++) for (let sx = 0; sx < W; sx++) {
        let mx = (reg.x + reg.pa * sx + reg.pb * sy) >> 8, my = (reg.y + reg.pc * sx + reg.pd * sy) >> 8;
        let c = backdrop;
        if (state.wrap) { mx &= MAP - 1; my &= MAP - 1; }
        if (mx >= 0 && mx < MAP && my >= 0 && my < MAP) c = px[my * MAP + mx];
        const i = (sy * W + sx) * 4;
        d[i] = c >> 16; d[i + 1] = c >> 8 & 255; d[i + 2] = c & 255; d[i + 3] = 255;
      }
      ctx.putImageData(img, 0, 0);
    }

    function fixed(v) { return (v / 256).toFixed(2); }
    function update() {
      reg = registers(state.cx, state.cy, state.degrees, state.scale);
      drawOverview();
      screen.redraw();
      regs.textContent =
        "BG2PA " + String(reg.pa).padStart(5) + "  (" + fixed(reg.pa) + ")    BG2PB " + String(reg.pb).padStart(5) + "  (" + fixed(reg.pb) + ")\n" +
        "BG2PC " + String(reg.pc).padStart(5) + "  (" + fixed(reg.pc) + ")    BG2PD " + String(reg.pd).padStart(5) + "  (" + fixed(reg.pd) + ")\n" +
        "BG2X  " + String(reg.x).padStart(7) + "  (" + fixed(reg.x) + ")\n" +
        "BG2Y  " + String(reg.y).padStart(7) + "  (" + fixed(reg.y) + ")";
    }

    const sliders = h("div", { class: "dsw-bgs-sliders" },
      dsw.slider({ label: "Across", min: 0, max: 511, value: state.cx, onInput: v => { state.cx = v; update(); } }),
      dsw.slider({ label: "Down", min: 0, max: 511, value: state.cy, onInput: v => { state.cy = v; update(); } }),
      dsw.slider({ label: "Turn", min: 0, max: 359, value: 0, format: v => v + "°", onInput: v => { state.degrees = v; update(); } }),
      dsw.slider({ label: "Scale", min: -2, max: 2, step: 0.25, value: 0, format: v => Math.round(Math.pow(2, v) * 100) + "%",
        onInput: v => { state.scale = Math.pow(2, v); update(); } }),
      dsw.toggle({ label: "Wrap around at the map's edges", onChange: v => { state.wrap = v; update(); } }));

    host.append(h("p", { class: "dsw-title", text: "Moving a layer" }), sliders,
      h("div", { class: "dsw-bgs-views dsw-section" },
        h("figure", {}, overview, h("figcaption", { class: "dsw-small", text: "The layer's map, 512 x 512 pixels. Red: the screen." })),
        h("figure", {}, h("div", { class: "dsw-bgs-screen" }, screen), h("figcaption", { class: "dsw-small", text: "The screen, 256 x 192." }))),
      h("p", { class: "dsw-small", text: "The layer's registers (in brackets, as numbers with fractions):" }), regs);
    update();
  });
})();
