// A screen's background memory (onboarding chapter 4): pick what each of BG0..BG3 is for and see
// where everything lands in the engine's background memory, in 16 KB blocks. The same rules as
// duality's layoutVram (duality/platform/screen_plan.cpp), with the size the VRAM recipe gives
// the screen as a choice. Rewritten from docs/learning/screen-plan.html section 4.
//
//     <div data-widget="bg-memory"></div>

(function () {
  "use strict";

  const BLOCK = 16 * 1024;
  const ALLOWED = [["Off", "Debug", "3D"], ["Off", "Labels"], ["Off", "Image", "Bitmap"], ["Off", "Image", "Bitmap"]];
  const ROLE_TEXT = {
    Off: "off", Debug: "debug text", Labels: "Labels", Image: "an Image layer (tiles)",
    Bitmap: "a Bitmap layer", "3D": "the 3D picture",
  };
  const KINDS = {
    small: { name: "Small things", swatch: "--dsw-series-1", what: "the debug font and the maps" },
    labels: { name: "Label tiles", swatch: "--dsw-series-4", what: "the tiles Labels draw text with" },
    map: { name: "Second map", swatch: "--dsw-series-1", what: "the second Image layer's map" },
    pool: { name: "Tile pool", swatch: "--dsw-series-3", what: "the Image layers' tiles" },
    bitmap: { name: "Bitmap", swatch: "--dsw-series-7", what: "one Bitmap layer, 256 x 256 at a byte a pixel" },
  };

  // layoutVram: blocks[i] = {kind, note} or null; problem: why it doesn't fit.
  function layout(roles, blockCount) {
    const out = { blocks: Array(blockCount).fill(null), poolTiles: 0, problem: null };
    const count = r => roles.filter(x => x === r).length;
    const used = Array(8).fill(false);
    used[0] = count("Debug") + count("Labels") + count("Image") > 0;
    if (used[0] && blockCount < 1)
      return fail(out, "the VRAM recipe gives this screen no background memory, so every layer must be Off (or 3D)");
    if (used[0]) out.blocks[0] = { kind: "small" };
    if (roles[1] === "Labels") {
      if (blockCount < 3) return fail(out, "Labels need 48 KB of background memory, and this screen has less");
      used[1] = used[2] = true;
      out.blocks[1] = out.blocks[2] = { kind: "labels" };
    }
    let top = blockCount;
    for (const bg of [2, 3]) if (roles[bg] === "Bitmap") {
      const base = top - 4;
      if (base < 0) return fail(out, "a bitmap needs 64 KB of background memory, and this screen has less");
      for (let b = base; b < top; b++) if (used[b])
        return fail(out, count("Bitmap") > 1 ? "two bitmaps take all 128 KB, so BG0 and BG1 must be off"
          : "a bitmap (64 KB) doesn't fit beside the Labels' tiles");
      for (let b = base; b < top; b++) { used[b] = true; out.blocks[b] = { kind: "bitmap", note: "BG" + bg }; }
      top = base;
    }
    const images = [2, 3].filter(bg => roles[bg] === "Image");
    if (images.length) {
      let lo = top;
      while (lo > 0 && !used[lo - 1] && (top - (lo - 1)) * 256 <= 1024) lo--;
      if (images.length === 2) {
        let mapBlock = -1;
        for (let b = 1; b < 4 && b < blockCount && mapBlock < 0; b++) if (!used[b] && (b < lo || b >= top)) mapBlock = b;
        if (mapBlock < 0 && lo < 4 && top - lo > 1) mapBlock = lo++;
        if (mapBlock < 0) return fail(out, "there's no room for the second Image layer's map");
        used[mapBlock] = true;
        out.blocks[mapBlock] = { kind: "map", note: "BG" + images[1] };
      }
      if (lo >= top) return fail(out, "there's no room left for the Image layers' tiles");
      for (let b = lo; b < top; b++) out.blocks[b] = { kind: "pool" };
      out.poolTiles = (top - lo) * 256;
    }
    return out;
  }
  function fail(out, why) { out.problem = why; return out; }

  dsw.define("bg-memory", host => {
    const { h } = dsw;
    const roles = ["Debug", "Labels", "Image", "Image"];
    let blockCount = 8;

    const map = dsw.memoryMap({ label: "The screen's background memory" });
    const result = h("p", { class: "dsw-te-caption", "aria-live": "polite" });
    const pool = dsw.counter({ label: "Tiles the pool holds", limit: 1024 });

    function render() {
      const l = layout(roles, blockCount);
      // Neighbouring blocks with the same use are drawn as one.
      const merged = [];
      l.blocks.forEach(b => {
        const last = merged[merged.length - 1];
        const key = b ? b.kind + (b.note || "") : "free";
        if (last && last.key === key) { last.bytes += BLOCK; return; }
        merged.push({ key, bytes: BLOCK, b });
      });
      map.update(l.problem ? [] : merged.map(m => m.b
        ? { name: KINDS[m.b.kind].name + (m.b.note ? " " + m.b.note : ""), bytes: m.bytes,
            swatch: "var(" + KINDS[m.b.kind].swatch + ")", title: KINDS[m.b.kind].what }
        : { name: "Free", bytes: m.bytes, swatch: null, title: "unused" }));
      pool.set(l.problem ? 0 : l.poolTiles);
      pool.style.display = l.problem ? "none" : "";
      result.textContent = l.problem
        ? l.problem.charAt(0).toUpperCase() + l.problem.slice(1) + "."
        : roles.map((r, bg) => "BG" + bg + " " + ROLE_TEXT[r]).join(", ") + ". " +
          (l.poolTiles ? "The Image layers share " + l.poolTiles + " tiles (tile 0 stays blank, so " +
            (l.poolTiles - 1) + " for pictures)." : "No Image layer, so no tile pool.");
      result.classList.toggle("dsw-refused", !!l.problem);
    }

    const pickers = roles.map((r, bg) => dsw.choice({
      label: "BG" + bg, value: r,
      options: ALLOWED[bg].map(v => ({ value: v, label: v })),
      onChange: v => { roles[bg] = v; render(); },
    }));
    const size = dsw.choice({
      label: "Background memory", value: 8,
      options: [8, 4, 2, 1].map(n => ({ value: n, label: n * 16 + " KB" })),
      onChange: v => { blockCount = Number(v); render(); },
    });

    host.append(
      h("p", { class: "dsw-title", text: "One screen's background memory" }),
      h("div", { class: "dsw-bgm-pickers" }, pickers),
      h("div", { class: "dsw-section" }, size),
      h("div", { class: "dsw-section" }, map),
      dsw.legend(Object.values(KINDS).filter(k => k !== KINDS.map).map(k => ({ label: k.name, swatch: "var(" + k.swatch + ")" }))
        .concat([{ label: "Free", swatch: null }])),
      pool, result);
    render();
  });
})();
