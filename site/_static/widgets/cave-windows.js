// Lanterns in a cave (onboarding chapter 7): a screen dimmed by a ScreenEnvironment's fade, with
// each lantern's light a window whose inside isn't dimmed, filled the way duality fills a screen's
// windows (nodes/2d/compositor/screen_window.h): Rect and Ellipse ScreenWindows take window 0, then window 1, in
// tree order, and more are left out (counted by the resource monitor); a ScreenWindow of shape
// Sprites is the sprite window, the opaque pixels of every sprite drawn as a window, so any number
// of lights can share it, each a sprite's shape (at most 64 x 64).
//
//     <div data-widget="cave-windows"></div>

(function () {
  "use strict";

  const W = 256, H = 128, RX = 36, RY = 26, GLOW_R = 20, MAX = 5;
  const PLACES = [{ x: 56, y: 70 }, { x: 196, y: 54 }, { x: 128, y: 92 }, { x: 98, y: 34 }, { x: 226, y: 104 }];
  const LAMP = [
    "..11..",
    ".1221.",
    "123321",
    "133331",
    "123321",
    ".1111.",
  ];
  const LAMP_COLOURS = { 1: [10, 6, 2], 2: [31, 22, 6], 3: [31, 31, 20] };
  const GEMS = [{ x: 40, y: 92, c: [10, 28, 31] }, { x: 150, y: 40, c: [31, 10, 20] }, { x: 210, y: 80, c: [12, 31, 12] },
    { x: 120, y: 104, c: [31, 28, 8] }, { x: 84, y: 24, c: [22, 14, 31] }];

  const to8 = c => (c << 3) | (c >> 2);
  const dimmed = (c, level) => c.map(v => v - ((v * level) >> 4));

  function rock(x, y) {
    const n = ((x >> 2) * 73856093 ^ (y >> 2) * 19349663) >>> 0, m = ((x * 2654435761) ^ (y * 40503)) >>> 0;
    const base = 9 + (n % 5);
    const crack = (x + 2 * y) % 37 === 0 || (3 * x - y + 400) % 53 === 0;
    return crack ? [4, 3, 3] : [base + (m % 3 === 0 ? 1 : 0), base - 1, base - 2];
  }

  dsw.define("cave-windows", host => {
    const { h } = dsw;
    let count = 2, spriteWindows = false, darkness = 12, selected = 1;
    const lamps = PLACES.map(p => ({ ...p }));

    // Which light each lamp gets: window 0, window 1, the sprite window, or none (left out).
    function lights() {
      return lamps.slice(0, count).map((l, i) => i < 2 ? "shaped" : spriteWindows ? "sprite" : "none");
    }

    const view = dsw.pixelCanvas({ width: W, height: H, maxScale: 3, label: "A cave lit by lanterns",
      draw() {
        const img = view.pixels(), kind = lights();
        for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
          let c = rock(x, y);
          for (const g of GEMS) if (Math.abs(x - g.x) + Math.abs(y - g.y) <= 3) c = Math.abs(x - g.x) + Math.abs(y - g.y) === 0 ? [31, 31, 31] : g.c;
          for (let i = 0; i < count; i++) {
            const px = x - (lamps[i].x - 3), py = y - (lamps[i].y - 3);
            if (px >= 0 && px < 6 && py >= 0 && py < 6 && LAMP[py][px] !== ".") c = LAMP_COLOURS[LAMP[py][px]];
          }
          // Inside any window the effect is off; outside, the fade dims.
          let lit = false;
          for (let i = 0; i < count && !lit; i++) {
            const dx = x + 0.5 - lamps[i].x, dy = y + 0.5 - lamps[i].y;
            if (kind[i] === "shaped") lit = (dx * dx) / (RX * RX) + (dy * dy) / (RY * RY) < 1;
            else if (kind[i] === "sprite") lit = dx * dx + dy * dy < GLOW_R * GLOW_R;
          }
          if (!lit) c = dimmed(c, darkness);
          const o = (y * W + x) * 4;
          img.data[o] = to8(c[0]); img.data[o + 1] = to8(c[1]); img.data[o + 2] = to8(c[2]); img.data[o + 3] = 255;
        }
        view.put(img);
      } });

    // Click to move the chosen lantern.
    view.style.cursor = "crosshair";
    view.addEventListener("click", e => {
      const r = view.getBoundingClientRect();
      lamps[selected].x = Math.round((e.clientX - r.left) / r.width * W);
      lamps[selected].y = Math.round((e.clientY - r.top) / r.height * H);
      update();
    });

    const caption = h("p", { "aria-live": "polite" });
    const picker = h("span", { class: "dsw-row" });

    function update() {
      selected = Math.min(selected, count - 1);
      picker.replaceChildren(dsw.choice({ label: "Click the cave to move", value: String(selected),
        options: lamps.slice(0, count).map((l, i) => ({ value: String(i), label: "lantern " + (i + 1) })),
        onChange: v => { selected = Number(v); } }));
      const kind = lights(), out = kind.filter(k => k === "none").length;
      caption.textContent =
        out ? (out === 1 ? "The third lantern stays dark. " : "Lanterns 3 and on stay dark. ") +
          "A screen has two windows you can shape, and they're taken, so duality leaves the rest out and the resource monitor counts them." :
        kind.includes("sprite") ? "Lanterns 3 and on light a sprite's shape: one sprite window is made of every sprite drawn as a window, so any number fit, but each light is at most 64 pixels across." :
        count === 2 ? "Two lanterns, two windows: inside each, the screen's dim is off. Add a third." :
        "One lantern, one window. Inside it the dim is off; everywhere else it's on.";
      view.redraw();
    }

    host.append(
      h("p", { class: "dsw-title", text: "Lanterns in a cave" }),
      view,
      h("div", { class: "dsw-section dsw-row" },
        h("button", { type: "button", text: "Add a lantern", onclick: () => { if (count < MAX) { count++; selected = count - 1; update(); } } }),
        h("button", { type: "button", text: "Remove one", onclick: () => { if (count > 1) { count--; update(); } } }),
        dsw.slider({ label: "Darkness", min: 0, max: 16, value: darkness, format: v => v + "/16", onInput: v => { darkness = v; update(); } })),
      h("div", { class: "dsw-section dsw-row" }, picker,
        dsw.toggle({ label: "Lanterns past two use the sprite window", onChange: v => { spriteWindows = v; update(); } })),
      caption);
    update();
  });
})();
