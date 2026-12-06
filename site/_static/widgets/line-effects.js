// A setting per line (onboarding chapter 7, from docs/learning/compositor.html section 5): a screen drawn
// line by line, each line from its own copy of the layer's placement, as duality's line table and
// the H-blank DMA give it. Two programs: a WaveEffect on a lake (each line shifted by a sine), and a
// PerspectiveEffect floor (each line one row of the floor, at distance focal * height / (y - horizon),
// nodes/2d/effects/perspective_effect.h). The sprites on them come from the sprite table, which isn't
// rewritten per line, so the boat doesn't ripple and the flag doesn't move with the floor.
//
//     <div data-widget="line-effects"></div>

(function () {
  "use strict";

  const W = 256, H = 192, LAKE = 104;
  const BOAT = [
    ".......1........",
    ".......12.......",
    ".......122......",
    ".......1222.....",
    ".......12222....",
    ".......1........",
    "3333333333333333",
    ".33444444444433.",
    "..333333333333..",
  ];
  const BOAT_COLOURS = { 1: [6, 4, 2], 2: [31, 31, 28], 3: [14, 7, 3], 4: [24, 14, 6] };
  const FLAG = [
    "1222222.",
    "1222222.",
    "12222222",
    "1222222.",
    "1.......",
    "1.......",
    "1.......",
    "1.......",
    "1.......",
    "1.......",
    "11......",
  ];
  const FLAG_COLOURS = { 1: [20, 20, 22], 2: [31, 6, 6] };

  const to8 = c => (c << 3) | (c >> 2);

  // The lake's picture: sky, hills, and the hills mirrored in the water.
  function hillTop(x) { return 70 + Math.round(12 * Math.sin(x / 29) + 6 * Math.sin(x / 11 + 2)); }
  function lakePicture(x, y) {
    x = ((x % W) + W) % W;
    if (y < LAKE) {
      if (y >= hillTop(x)) return (x + y) % 9 === 0 ? [5, 12, 5] : [6, 15, 6];
      return [14 + (y >> 4), 20 + (y >> 4), 31];
    }
    const mirror = 2 * LAKE - y; // the reflection
    const streak = (y - LAKE) % 6 === 0;
    if (mirror >= hillTop(x)) return streak ? [6, 14, 16] : [3, 10, 14];
    return streak ? [16, 24, 31] : [8, 16, 28];
  }
  // The floor: a 512 x 512 map of checks with a road through it.
  function floorPicture(x, y) {
    x = ((x % 512) + 512) % 512; y = ((y % 512) + 512) % 512;
    if (Math.abs(x - 256) < 20) return Math.abs(x - 256) < 2 && (y & 31) < 16 ? [31, 31, 31] : [10, 10, 12];
    return ((x >> 5) + (y >> 5)) & 1 ? [8, 20, 8] : [6, 16, 6];
  }
  function spriteAt(rows, colours, x0, y0, x, y) {
    const px = x - x0, py = y - y0;
    if (py < 0 || py >= rows.length || px < 0 || px >= rows[0].length) return null;
    const c = rows[py][px];
    return c === "." ? null : colours[c];
  }

  dsw.define("line-effects", host => {
    const { h } = dsw;
    let program = "wave", amplitude = 4, wavelength = 32, horizon = 64, turn = 0, phase = 0, paused = false, hover = -1, dirty = true;

    // The line table: for each line, where the layer starts (refX, refY) and how far one screen
    // pixel steps in the map (pa, pc), as a line effect leaves it.
    function table() {
      const lines = [];
      for (let y = 0; y < H; y++) {
        if (program === "wave") {
          const shift = y >= LAKE ? amplitude * Math.sin(phase + y * 2 * Math.PI / wavelength) : 0;
          lines.push({ refX: -shift, refY: y, pa: 1, pc: 0, shift });
        } else {
          const d = y - horizon;
          if (d <= 0) { lines.push(null); continue; }
          const a = turn * Math.PI / 180, height = 32, focal = 160, distance = focal * height / d, step = height / d;
          const fx = Math.sin(a), fy = -Math.cos(a), rx = Math.cos(a), ry = Math.sin(a);
          const camX = 256, camY = 400 - phase * 12;
          lines.push({ refX: camX + distance * fx - 128 * step * rx, refY: camY + distance * fy - 128 * step * ry,
            pa: step * rx, pc: step * ry, distance, step });
        }
      }
      return lines;
    }

    let lines = [];
    const view = dsw.pixelCanvas({ width: W, height: H, maxScale: 2, label: "A screen drawn line by line",
      draw() {
        const img = view.pixels();
        lines = table();
        for (let y = 0; y < H; y++) {
          const L = lines[y];
          for (let x = 0; x < W; x++) {
            let c;
            if (program === "wave") c = lakePicture(Math.floor(L.refX + x), y);
            else c = L ? floorPicture(Math.floor(L.refX + L.pa * x), Math.floor(L.refY + L.pc * x)) : [20 + (y >> 4), 22 + (y >> 5), 31];
            const s = program === "wave" ? spriteAt(BOAT, BOAT_COLOURS, 120, LAKE + 14, x, y) : spriteAt(FLAG, FLAG_COLOURS, 168, horizon + 40, x, y);
            if (s) c = s;
            const o = (y * W + x) * 4;
            img.data[o] = to8(c[0]); img.data[o + 1] = to8(c[1]); img.data[o + 2] = to8(c[2]); img.data[o + 3] = 255;
          }
        }
        view.put(img);
        showLine();
      } });

    const readout = h("p", { class: "dsw-small", style: "min-height: 2.9em" });
    function showLine() {
      if (hover < 0) { readout.textContent = "Point at a line to see its entry in the table."; return; }
      const L = lines[hover];
      readout.textContent = "Line " + hover + ": " + (program === "wave" ?
        (L.shift ? "the layer moved " + Math.abs(L.shift).toFixed(1) + " pixels " + (L.shift > 0 ? "right" : "left") : "the layer where it is") :
        L ? "the floor " + Math.round(L.distance) + " pixels ahead, one screen pixel " + L.step.toFixed(2) + " pixels of the floor" :
          "above the horizon, the layer shows nothing (the sky is the backdrop)") + ".";
    }
    view.addEventListener("pointermove", e => {
      const r = view.getBoundingClientRect();
      hover = Math.max(0, Math.min(H - 1, Math.floor((e.clientY - r.top) / r.height * H)));
      showLine();
    });
    view.addEventListener("pointerleave", () => { hover = -1; showLine(); });

    const caption = h("p", { "aria-live": "polite" });
    const waveControls = h("div", { class: "dsw-row" },
      dsw.slider({ label: "Amplitude", min: 0, max: 16, value: amplitude, format: v => v + " px", onInput: v => { amplitude = v; dirty = true; } }),
      dsw.slider({ label: "Wavelength", min: 8, max: 96, value: wavelength, format: v => v + " lines", onInput: v => { wavelength = v; dirty = true; } }));
    const floorControls = h("div", { class: "dsw-row" },
      dsw.slider({ label: "Horizon", min: 16, max: 120, value: horizon, format: v => "line " + v, onInput: v => { horizon = v; dirty = true; } }),
      dsw.slider({ label: "Turn", min: -180, max: 180, value: turn, format: v => v + "°", onInput: v => { turn = v; dirty = true; } }));

    function setProgram(p) {
      program = p;
      waveControls.style.visibility = p === "wave" ? "visible" : "hidden";
      floorControls.style.visibility = p === "wave" ? "hidden" : "visible";
      dirty = true;
      caption.textContent = p === "wave" ?
        "Each line of the lake is shifted by a little more or less than the one above, and the water ripples. The boat doesn't: it's a sprite, and sprites come from the sprite table, which stays the same for the whole frame." :
        "Each line below the horizon shows one row of the floor, nearer rows bigger. The flag is a sprite and stays where it is while the floor turns and rushes past, because sprites aren't part of the layer. A game places and scales them itself.";
    }
    const pause = h("button", { type: "button", text: "Pause", onclick: () => { paused = !paused; pause.textContent = paused ? "Play" : "Pause"; } });

    host.append(
      h("p", { class: "dsw-title", text: "A different setting on every line" }),
      view, readout,
      h("div", { class: "dsw-section dsw-row" },
        dsw.choice({ value: "wave", options: [{ value: "wave", label: "WaveEffect on a lake" }, { value: "floor", label: "PerspectiveEffect floor" }],
          onChange: setProgram }), pause),
      h("div", { class: "dsw-section dsw-le-stack" }, waveControls, floorControls),
      caption);
    setProgram("wave");

    // Animate only while on screen.
    let visible = false;
    new IntersectionObserver(entries => { visible = entries[0].isIntersecting; }).observe(view);
    (function tick() {
      if (visible && (!paused || dirty)) {
        if (!paused) phase += 0.06;
        dirty = false;
        view.redraw();
      }
      requestAnimationFrame(tick);
    })();
  });
})();
