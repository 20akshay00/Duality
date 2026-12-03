// Tiles and a map (onboarding chapter 4): a screen-sized picture cut into 8x8 tiles, each distinct
// tile stored once, and a count of them against the 1023 a screen's image layers can hold in
// duality. Click a cell to light up every cell that uses the same tile. Speckles change one pixel
// in some cells, which makes each of those cells a tile of its own. Numbers:
// site/onboarding/numbers.md, "Backgrounds".
//
//     <div data-widget="tile-map"></div>

(function () {
  "use strict";

  const H = 192, POOL = 1023;

  // --- The pictures, as 0xRRGGBB per pixel ----------------------------------------------------

  const SKY = [0x2a5aa8, 0x3466b4, 0x3e72c0, 0x4a80cc, 0x588ed6, 0x689ce0, 0x78aae6, 0x88b6ec,
    0x98c2f0, 0xa8ccf2, 0xb8d6f4, 0xc8e0f6];

  // A level built from 16x16 pieces: sky in flat bands, clouds, a sun, bricks, grass and dirt.
  function levelPixel(x, y) {
    const tx = x >> 4, ty = y >> 4, px = x & 15, py = y & 15;
    const hill = (tx % 16 >= 5 && tx % 16 < 9) ? 1 : 0;
    const ground = 9 - hill;
    if (ty > ground) return (px * 3 + py * 5) % 11 ? 0x8a5a32 : 0x6e4526;               // dirt
    if (ty === ground) {                                                                 // grass on dirt
      if (py < 4 || (py < 6 && (px * 5) % 7 < 3)) return py ? 0x5fbf3f : 0x8fdf5f;
      return (px * 3 + py * 5) % 11 ? 0x8a5a32 : 0x6e4526;
    }
    if (ty === 5 && tx % 16 >= 10 && tx % 16 < 14) {                                    // bricks
      if (py % 8 === 7 || (px + (py >= 8 ? 4 : 0)) % 8 === 7) return 0x5a2b20;
      return py % 8 ? 0xb4523a : 0xd06a4e;
    }
    // The sun and the clouds are mirror symmetric about a cell edge, so their halves are mirrored tiles.
    const sx = x - 232 + 0.5, sy = y - 32 + 0.5;                                        // the sun
    if (sx * sx + sy * sy <= 20 * 20) return sx * sx + sy * sy <= 14 * 14 ? 0xfff6c0 : 0xffe070;
    const cx = x % 128 - 48 + 0.5, cy = y - 56 + 0.5;                                     // clouds, every 128 px
    if ((cx / 28) ** 2 + (cy / 9) ** 2 <= 1 || (cx / 14) ** 2 + ((cy + 7) / 8) ** 2 <= 1)
      return cy > 4 ? 0xdde6f0 : 0xf4f6f8;
    return SKY[Math.min(y >> 4, SKY.length - 1)];
  }

  // Smooth colour everywhere: no two tiles alike.
  function paintingPixel(x, y) {
    const v = Math.sin(x / 19) + Math.sin(y / 13) + Math.sin((x + y) / 23) + Math.sin(Math.hypot(x - 128, y - 96) / 11);
    const t = Math.floor((v + 4) / 8 * 63) / 63;
    const r = 100 + 60 * Math.sin(6.283 * t), g = 70 + 40 * Math.sin(6.283 * t + 2.1), b = 150 + 70 * Math.sin(6.283 * t + 4.2);
    return (Math.round(r) << 16) | (Math.round(g) << 8) | Math.round(b);
  }

  // A fixed scatter: which cells get a speckle at a given share (the same cells as it grows), and
  // where in the cell and in which colour, so that no two speckled cells end up alike.
  function hash(c) { let h = Math.imul(c ^ 0x9e3779b9, 0x85ebca6b); h ^= h >>> 13; h = Math.imul(h, 0xc2b2ae35); return (h ^ h >>> 16) >>> 0; }
  function cellRank(c) { return hash(c) / 4294967296; }

  function makePicture(kind, width, speckles) {
    const px = new Uint32Array(width * H);
    const f = kind === "painting" ? paintingPixel : levelPixel;
    for (let y = 0; y < H; y++) for (let x = 0; x < width; x++) px[y * width + x] = f(x, y);
    const cols = width / 8;
    for (let c = 0; c < cols * (H / 8); c++) if (cellRank(c) < speckles) {
      const k = hash(c + 7919);
      const x = (c % cols) * 8 + (k & 7), y = Math.floor(c / cols) * 8 + (k >> 3 & 7);
      px[y * width + x] = k >>> 8 & 0xffffff;
    }
    return px;
  }

  // --- Cutting into tiles -----------------------------------------------------------------------

  // Each cell's tile, as a number; with `mirrors`, a tile and its flipped copies are one.
  function cutTiles(px, width, mirrors) {
    const cols = width / 8, rows = H / 8, ids = new Map(), cellTile = new Int32Array(cols * rows);
    const read = (cx, cy, fx, fy) => {
      let s = "";
      for (let y = 0; y < 8; y++) for (let x = 0; x < 8; x++)
        s += px[(cy * 8 + (fy ? 7 - y : y)) * width + cx * 8 + (fx ? 7 - x : x)].toString(36) + ",";
      return s;
    };
    for (let cy = 0; cy < rows; cy++) for (let cx = 0; cx < cols; cx++) {
      let key = read(cx, cy, false, false);
      if (mirrors) for (const [fx, fy] of [[true, false], [false, true], [true, true]]) {
        const k = read(cx, cy, fx, fy);
        if (k < key) key = k;
      }
      if (!ids.has(key)) ids.set(key, ids.size);
      cellTile[cy * cols + cx] = ids.get(key);
    }
    return { cols, rows, cellTile, distinct: ids.size };
  }

  dsw.define("tile-map", host => {
    const { h } = dsw;
    let kind = "level", wide = false, speckles = 0, mirrors = true, grid = true, selected = -1;
    let width = 0, px, cut, canvas;

    // The kit's canvas keeps the size it was made with, so a new width means a new canvas.
    const holder = h("div", { class: "dsw-section dsw-tm-canvas" });
    function makeCanvas() {
      canvas = dsw.pixelCanvas({ width, height: H, maxScale: 3, label: "The picture, cut into 8x8 tiles", draw });
      canvas.style.cursor = "pointer";
      canvas.addEventListener("click", e => {
        const r = canvas.getBoundingClientRect();
        const x = Math.floor((e.clientX - r.left) / r.width * width), y = Math.floor((e.clientY - r.top) / r.height * H);
        const cell = (y >> 3) * cut.cols + (x >> 3);
        selected = selected === cell ? -1 : cell;
        canvas.redraw();
        report();
      });
      holder.replaceChildren(canvas);
    }
    const tiles = dsw.counter({ label: "Distinct tiles", limit: POOL });
    const memory = h("p", { class: "dsw-small", "aria-live": "polite" });
    const caption = h("p", { class: "dsw-te-caption", "aria-live": "polite" });

    function rebuild() {
      const newWidth = wide ? 512 : 256;
      px = makePicture(kind, newWidth, speckles);
      cut = cutTiles(px, newWidth, mirrors);
      selected = -1;
      if (newWidth !== width) { width = newWidth; makeCanvas(); }
      else canvas.redraw();
      report();
    }

    function draw(ctx) {
      if (!px) return;
      const img = ctx.createImageData(width, H), d = img.data;
      const tile = selected >= 0 ? cut.cellTile[selected] : -1;
      for (let y = 0; y < H; y++) for (let x = 0; x < width; x++) {
        const c = px[y * width + x], i = (y * width + x) * 4;
        let r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
        const cell = (y >> 3) * cut.cols + (x >> 3);
        if (tile >= 0 && cut.cellTile[cell] !== tile) { r = r * 0.3; g = g * 0.3; b = b * 0.3; }
        else if (grid && ((x & 7) === 0 || (y & 7) === 0)) { r = r * 0.75; g = g * 0.75; b = b * 0.75; }
        d[i] = r; d[i + 1] = g; d[i + 2] = b; d[i + 3] = 255;
      }
      ctx.putImageData(img, 0, 0);
    }

    function report() {
      const cells = cut.cols * cut.rows;
      tiles.set(cut.distinct);
      const tileBytes = cut.distinct * 64, mapBytes = cells * 2;
      memory.textContent = cells + " cells. As tiles: " + cut.distinct + " x 64 bytes + a map of " + dsw.size(mapBytes) +
        " = " + dsw.size(tileBytes + mapBytes) + ". As a bitmap, a byte a pixel: " + dsw.size(width * H) + ".";
      if (selected >= 0) {
        const t = cut.cellTile[selected];
        let n = 0;
        for (const c of cut.cellTile) n += c === t;
        caption.textContent = n === 1
          ? "This cell's tile appears nowhere else, so it costs 64 bytes on its own."
          : "This tile is stored once and used in " + n + " cells" + (mirrors ? ", some of them perhaps mirrored." : ".") +
            " Click it again to see the whole picture.";
      } else
        caption.textContent = cut.distinct > POOL
          ? "That's " + (cut.distinct - POOL) + " tiles more than a screen's image layers can hold."
          : "Click a cell to light up every cell that uses the same tile.";
    }

    const controls = h("div", { class: "dsw-row" },
      dsw.choice({ label: "Picture", value: kind, options: [{ value: "level", label: "A level" }, { value: "painting", label: "A painting" }],
        onChange: v => { kind = v; rebuild(); } }),
      dsw.slider({ label: "Speckles", min: 0, max: 100, step: 5, value: 0, format: v => v + "% of cells",
        onInput: v => { speckles = v / 100; rebuild(); } }));
    const toggles = h("div", { class: "dsw-row dsw-section" },
      dsw.toggle({ label: "Two screens wide", onChange: v => { wide = v; rebuild(); } }),
      dsw.toggle({ label: "Mirrored tiles count as one", checked: true, onChange: v => { mirrors = v; rebuild(); } }),
      dsw.toggle({ label: "Show the grid", checked: true, onChange: v => { grid = v; canvas.redraw(); } }));

    host.append(h("p", { class: "dsw-title", text: "Tiles and a map" }), controls, toggles,
      holder, tiles, memory, caption);
    rebuild();
  });
})();
