// One blend per screen (onboarding chapter 7): a ghost, a coin and a lake, drawn the way a 2D
// engine and duality draw them (docs/learning/transitions.html, "Translucency"), beside the way a PC's graphics card would.
//
// The DS's rules, as the PC host models them (platform/pc/ds_display/display_emulator.cpp, applyEffects):
// - A see-through pixel blends with the pixel of the layer under it: min(31, (A * EVA + B * EVB) / 16)
//   per 5-bit channel, EVA the level in sixteenths and EVB 16 - EVA. Sprites are merged into one
//   layer before that, so a see-through sprite never blends with a sprite under it.
// - A screen has one EVA. duality gives it the frontmost see-through sprite's level, else the front
//   see-through layer's; a layer at another level is drawn at the screen's.
// - One colour effect per screen: with a dim on, see-through layers are drawn solid, but see-through
//   sprites still blend (the hardware blends them in any mode), and a blended pixel isn't dimmed.
//
//     <div data-widget="translucency"></div>

(function () {
  "use strict";

  const W = 256, H = 128, SHORE = 82;
  const GHOST = [
    ".....111111.....",
    "...1122222211...",
    "..122222222221..",
    ".12222222222221.",
    ".12233222233221.",
    "1222332222332221",
    "1222222222222221",
    "1222222442222221",
    "1222222442222221",
    "1222222222222221",
    "1222222222222221",
    "1222222222222221",
    "1222222222222221",
    "1221222112221221",
    "121.1221..1221.1",
    "1....11....11...",
  ];
  const GHOST_COLOURS = { 1: [20, 22, 28], 2: [29, 30, 31], 3: [4, 4, 10], 4: [8, 6, 14] };
  const COIN = [
    "..1111..",
    ".122221.",
    "12233221",
    "12322321",
    "12322321",
    "12233221",
    ".122221.",
    "..1111..",
  ];
  const COIN_COLOURS = { 1: [16, 9, 1], 2: [31, 24, 5], 3: [31, 30, 18] };
  const COINS = [{ x: 112, y: 52 }, { x: 128, y: 52 }, { x: 144, y: 52 }];

  const to8 = c => (c << 3) | (c >> 2);
  const mix = (a, b, eva, evb) => a.map((v, i) => Math.min(31, (v * eva + b[i] * evb) >> 4));
  const dimmed = (c, level) => c.map(v => v - ((v * level) >> 4));

  function backAt(x, y) {
    if (y >= SHORE) return [24, 21, 12]; // sand under the water
    const hill = 62 + Math.round(8 * Math.sin(x / 23) + 5 * Math.sin(x / 9 + 1));
    if (y >= hill) return (x * 7 + y * 3) % 11 === 0 ? [7, 15, 5] : [9, 18, 6];
    return [12 + (y >> 4), 20 + (y >> 3), 31]; // sky, lighter towards the hills
  }
  function lakeAt(x, y) {
    if (y < SHORE) return null;
    return (y - SHORE) % 9 === 0 && (x + (y >> 1)) % 16 < 9 ? [12, 22, 31] : [4, 12, 26];
  }
  function spriteAt(rows, colours, x0, y0, x, y) {
    const px = x - x0, py = y - y0;
    if (py < 0 || py >= rows.length || px < 0 || px >= rows[0].length) return null;
    const c = rows[py][px];
    return c === "." ? null : colours[c];
  }

  dsw.define("translucency", host => {
    const { h } = dsw;
    let ghostX = 96, ghostY = 44, ghostLevel = 8, lakeLevel = 12, dim = 0, onPc = false;

    const view = dsw.pixelCanvas({ width: W, height: H, maxScale: 3, label: "A ghost, three coins and a lake",
      draw() {
        const img = view.pixels();
        // duality's one level for the screen: the see-through sprite's, else the lake's.
        const level = ghostLevel < 16 ? ghostLevel : lakeLevel;
        for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
          const back = backAt(x, y), lake = lakeLevel > 0 ? lakeAt(x, y) : null; // level 0: not drawn
          let coin = null;
          for (const c of COINS) coin = coin || spriteAt(COIN, COIN_COLOURS, c.x - 4, c.y - 4, x, y);
          const ghost = ghostLevel > 0 ? spriteAt(GHOST, GHOST_COLOURS, ghostX - 8, ghostY - 8, x, y) : null;
          let c;
          if (onPc) {
            c = back;
            if (lake) c = mix(lake, c, lakeLevel, 16 - lakeLevel);
            if (coin) c = coin;
            if (ghost) c = mix(ghost, c, ghostLevel, 16 - ghostLevel);
            c = dimmed(c, dim);
          } else {
            const layer = lake || back;
            if (ghost && ghostLevel < 16) c = mix(ghost, layer, ghostLevel, 16 - ghostLevel); // over the layer, never the coin
            else if (ghost) c = dimmed(ghost, dim);
            else if (coin) c = dimmed(coin, dim);
            else if (lake && lakeLevel < 16 && dim === 0) c = mix(lake, back, level, 16 - level);
            else c = dimmed(layer, dim);
          }
          const o = (y * W + x) * 4;
          img.data[o] = to8(c[0]); img.data[o + 1] = to8(c[1]); img.data[o + 2] = to8(c[2]); img.data[o + 3] = 255;
        }
        view.put(img);
      } });

    // Drag the ghost.
    let dragging = false;
    function moveTo(e) {
      const r = view.getBoundingClientRect();
      ghostX = Math.max(8, Math.min(W - 8, Math.round((e.clientX - r.left) / r.width * W)));
      ghostY = Math.max(8, Math.min(H - 8, Math.round((e.clientY - r.top) / r.height * H)));
      update();
    }
    view.style.cursor = "grab";
    view.style.touchAction = "none";
    view.addEventListener("pointerdown", e => { dragging = true; view.setPointerCapture(e.pointerId); moveTo(e); });
    view.addEventListener("pointermove", e => { if (dragging) moveTo(e); });
    view.addEventListener("pointerup", () => { dragging = false; });

    const caption = h("p", { "aria-live": "polite" });

    function update() {
      const overCoin = ghostLevel > 0 && COINS.some(c => Math.abs(c.x - ghostX) < 12 && Math.abs(c.y - ghostY) < 12);
      const overLake = ghostLevel > 0 && ghostY + 8 > SHORE;
      const notes = [];
      if (onPc) {
        notes.push("This is the picture a PC would draw: each thing at its own opacity, one over the other, and the dim over all of it. Switch back to compare.");
      } else {
        if (overCoin && ghostLevel < 16)
          notes.push("The coins under the ghost are gone, not faded: a see-through sprite blends with the layer under it, never with another sprite.");
        if (lakeLevel < 16 && ghostLevel < 16 && ghostLevel > 0 && lakeLevel !== ghostLevel && dim === 0)
          notes.push("The lake is drawn at the ghost's level, " + ghostLevel + "/16, not its own " + lakeLevel + "/16, because the screen has one level and the see-through sprite's wins.");
        if (overLake && ghostLevel < 16 && lakeLevel < 16 && dim === 0)
          notes.push("Under the ghost the lake looks solid: only two things blend, the ghost and the lake, so the sand doesn't show there.");
        if (dim > 0 && lakeLevel < 16)
          notes.push("With the dim on the lake is solid: the screen's one colour effect is busy dimming.");
        if (dim > 0 && ghostLevel > 0 && ghostLevel < 16)
          notes.push("The ghost isn't dimmed: a see-through sprite blends in any mode, and a blended pixel skips the dim.");
        if (!notes.length)
          notes.push(ghostLevel === 0 ? "At level 0 the ghost isn't drawn at all." :
            "Drag the ghost over the coins, then down over the lake.");
      }
      caption.textContent = notes.join(" ");
      view.redraw();
    }

    const sixteenths = v => v + "/16";
    host.append(
      h("p", { class: "dsw-title", text: "One blend per screen" }),
      view,
      h("div", { class: "dsw-section dsw-row" },
        dsw.slider({ label: "Ghost", min: 0, max: 16, value: ghostLevel, format: sixteenths, onInput: v => { ghostLevel = v; update(); } }),
        dsw.slider({ label: "Lake", min: 0, max: 16, value: lakeLevel, format: sixteenths, onInput: v => { lakeLevel = v; update(); } }),
        dsw.slider({ label: "Dim", min: 0, max: 16, value: dim, format: sixteenths, onInput: v => { dim = v; update(); } })),
      h("div", { class: "dsw-section" },
        dsw.choice({ label: "Drawn by", value: "ds", options: [{ value: "ds", label: "the DS" }, { value: "pc", label: "a PC" }],
          onChange: v => { onPc = v === "pc"; update(); } })),
      caption);
    update();
  });
})();
