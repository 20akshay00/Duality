// Texture memory (onboarding chapter 8): the 3D engine's texture slots as a VRAM recipe maps them,
// and models' textures entering and leaving the scene. Each texture is placed the way duality
// places it, and when one can't be placed the game stops with duality's message: sometimes with
// plenty of memory free, because a compressed texture needs slot 1 for its index, or because the
// free memory is in pieces.
//
// The placement copies platform/three_d/texture_memory.cpp (TextureMemory::allocateTexels,
// allocateCompressed4x4, allocatePalette) and the messages render/textures/textures_3d.cpp's upload; keep
// the two the same. The recipes' slots and palette memory are platform/vram_recipe.cpp's.
// Numbers: site/onboarding/numbers.md.
//
//     <div data-widget="texture-memory"></div>

(function () {
  "use strict";

  const KB = 1024, SLOT = 128 * KB, ALIGN = 8;
  const RECIPES = {
    "3D": { slots: [0], palettes: 16 * KB, title: "bank A for textures, G (16 KB) for their palettes" },
    "3DBigTextures": { slots: [0, 1], palettes: 16 * KB, title: "banks A and B for textures, G for palettes" },
    "3DAllVram": { slots: [0, 1, 2, 3], palettes: 64 * KB, title: "banks A to D for textures, E (64 KB) for palettes" },
  };
  // Texel bytes: width x height x bits / 8; Compressed4x4 adds half as much again as its index.
  const TEXTURES = [
    { id: "floor", label: "Floor tiles", w: 128, h: 128, frames: 1, format: "Palette16", bits: 4, colours: 16, swatch: "--dsw-series-1" },
    { id: "wall", label: "Brick wall", w: 256, h: 256, frames: 1, format: "Palette256", bits: 8, colours: 256, swatch: "--dsw-series-2" },
    { id: "hero", label: "Hero, 8 frames", w: 64, h: 64, frames: 8, format: "Palette256", bits: 8, colours: 256, swatch: "--dsw-series-4" },
    { id: "glass", label: "Glass", w: 128, h: 128, frames: 1, format: "A3I5", bits: 8, colours: 32, swatch: "--dsw-series-5" },
    { id: "sky", label: "Sky, compressed", w: 256, h: 256, frames: 1, format: "Compressed4x4", bits: 2, colours: 600, swatch: "--dsw-series-6" },
    { id: "photo", label: "Title photo", w: 256, h: 256, frames: 1, format: "Direct", bits: 16, colours: 0, swatch: "--dsw-series-7" },
  ];
  const texelBytes = t => t.w * t.h * t.bits / 8 * t.frames;
  const indexBytes = t => t.format === "Compressed4x4" ? t.w * t.h / 8 * t.frames : 0;

  // A first-fit span list over one address space, like core/memory/span_allocator.h.
  function spans() {
    let list = [];
    const alignUp = (v, a) => Math.ceil(v / a) * a;
    return {
      clear() { list = []; },
      all() { return list; },
      take(start, size, owner) { list.push({ start, size, owner }); list.sort((a, b) => a.start - b.start); },
      free(owner) { list = list.filter(s => s.owner !== owner); },
      taken(skip) { return list.filter(s => s.owner !== skip).reduce((n, s) => n + s.size, 0); },
      find(size, align, low, high) {
        let at = alignUp(low, align);
        for (const s of list) {
          if (s.start + s.size <= at) continue;
          if (s.start >= at + size) break;
          at = alignUp(s.start + s.size, align);
        }
        return at + size <= high ? at : -1;
      },
      // The end of whatever overlaps [at, at + size), or `at` when nothing does.
      overlapEnd(at, size) {
        let end = at;
        for (const s of list) if (s.start < at + size && s.start + s.size > at) end = Math.max(end, s.start + s.size);
        return end;
      },
    };
  }

  dsw.define("texture-memory", host => {
    const { h } = dsw;
    let recipe = "3D", stopped = false;
    const texels = spans(), palettes = spans();
    const loaded = {}; // id -> true
    const toggles = {};
    const message = h("p", { class: "dsw-sm-message", "aria-live": "polite" });

    function reset() {
      texels.clear(); palettes.clear(); stopped = false;
      for (let s = 0; s < 4; s++) if (!RECIPES[recipe].slots.includes(s)) texels.take(s * SLOT, SLOT, "unmapped");
      for (const t of TEXTURES) { loaded[t.id] = false; toggles[t.id] && toggles[t.id].set(false); }
    }
    const mapped = () => RECIPES[recipe].slots.length * SLOT;
    const slotMapped = s => RECIPES[recipe].slots.includes(s);

    // TextureMemory::allocateCompressed4x4: texels in slot 0 or 2, the index in slot 1 at the
    // place the hardware works out from the texels' address.
    function placeCompressed(t) {
      if (!slotMapped(1)) return -1;
      const tb = texelBytes(t), ib = indexBytes(t);
      for (const slot of [0, 2]) {
        if (!slotMapped(slot)) continue;
        const slotStart = slot * SLOT, indexBase = slot === 0 ? SLOT : SLOT + SLOT / 2;
        let at = slotStart;
        while (at + tb <= slotStart + SLOT) {
          const texelsFreeFrom = texels.overlapEnd(at, tb);
          if (texelsFreeFrom !== at) { at = Math.ceil(texelsFreeFrom / ALIGN) * ALIGN; continue; }
          const index = indexBase + (at - slotStart) / 2;
          const indicesFreeFrom = texels.overlapEnd(index, ib);
          if (indicesFreeFrom !== index) { at = slotStart + Math.ceil((indicesFreeFrom - indexBase) * 2 / ALIGN) * ALIGN; continue; }
          texels.take(at, tb, t.id);
          texels.take(index, ib, t.id + "/index");
          return at;
        }
      }
      return -1;
    }
    // TextureMemory::allocateTexels: out of slot 1 while possible (slot 3, slots 2-3, slot 0), then anywhere.
    function place(t) {
      if (t.format === "Compressed4x4") return placeCompressed(t);
      for (const [low, high] of [[3 * SLOT, 4 * SLOT], [2 * SLOT, 4 * SLOT], [0, SLOT], [0, 4 * SLOT]]) {
        const at = texels.find(texelBytes(t), ALIGN, low, high);
        if (at >= 0) { texels.take(at, texelBytes(t), t.id); return at; }
      }
      return -1;
    }

    function load(t) {
      const takenKB = Math.floor(texels.taken("unmapped") / KB), mappedKB = mapped() / KB;
      if (place(t) < 0) {
        const free = mapped() - texels.taken("unmapped");
        const why = t.format === "Compressed4x4" && !slotMapped(1)
          ? ` This recipe has no slot 1, where a compressed texture's index has to go, so it fits nowhere, with ${dsw.size(free)} free.`
          : free >= texelBytes(t) + indexBytes(t) ? ` There are ${dsw.size(free)} free in all, but no gap of ${dsw.size(texelBytes(t))} in a place this format can use.` : "";
        return { refused: `duality stops the game: "3D texture memory full: no room for ${t.frames} frame${t.frames > 1 ? "s" : ""} of ${t.w}x${t.h} (${takenKB} of ${mappedKB} KB taken)".` + why };
      }
      if (t.colours) {
        const bytes = t.colours * 2, at = palettes.find(bytes, t.format === "Palette4" ? 8 : 16, 0, RECIPES[recipe].palettes);
        if (at < 0) {
          texels.free(t.id); texels.free(t.id + "/index");
          return { refused: `duality stops the game: "3D texture palette memory full: no room for ${t.colours} colours (${palettes.taken()} of ${RECIPES[recipe].palettes} bytes taken)".` };
        }
        palettes.take(at, bytes, t.id);
      }
      return `The ${t.id} texture goes in as ${dsw.size(texelBytes(t))} of ${t.format} texels in slot ${slotOf(t.id)}` +
        (indexBytes(t) ? `, with ${dsw.size(indexBytes(t))} of block index in slot 1 at the place tied to them` : "") +
        (t.colours ? `, and ${t.colours * 2} bytes of palette.` : ", with no palette.");
    }
    function slotOf(id) { const s = texels.all().find(x => x.owner === id); return s ? Math.floor(s.start / SLOT) : -1; }
    function unload(t) {
      texels.free(t.id); texels.free(t.id + "/index"); palettes.free(t.id);
      return `The ${t.id} texture leaves the scene, and its ${dsw.size(texelBytes(t) + indexBytes(t))} are free again.`;
    }

    const BAR = 28, GAP = 6, LABEL = 46;
    const map = dsw.pixelCanvas({ width: 320, height: 4 * (BAR + GAP) + BAR + 4, maxScale: 2, label: "Texture slots 0 to 3 and texture palette memory",
      draw(ctx, c) {
        const ink = dsw.colour(host, "--dsw-ink") || "#222", line = dsw.colour(host, "--dsw-line") || "#ccc";
        ctx.clearRect(0, 0, c.width, c.height);
        ctx.font = "9px sans-serif"; ctx.textBaseline = "middle";
        const width = c.width - LABEL;
        const swatch = owner => { const t = TEXTURES.find(x => owner.startsWith(x.id)); return dsw.colour(host, t.swatch); };
        for (let s = 0; s < 4; s++) {
          const y = s * (BAR + GAP);
          ctx.fillStyle = ink; ctx.fillText("slot " + s, 0, y + BAR / 2);
          ctx.fillStyle = line; ctx.fillRect(LABEL, y, width, BAR);
          if (!slotMapped(s)) {
            ctx.fillStyle = ink; ctx.fillText("not given to 3D by this recipe", LABEL + 6, y + BAR / 2);
            continue;
          }
          for (const sp of texels.all()) {
            if (sp.owner === "unmapped" || sp.start >= (s + 1) * SLOT || sp.start + sp.size <= s * SLOT) continue;
            const x0 = LABEL + (Math.max(sp.start, s * SLOT) - s * SLOT) / SLOT * width;
            const x1 = LABEL + (Math.min(sp.start + sp.size, (s + 1) * SLOT) - s * SLOT) / SLOT * width;
            ctx.fillStyle = swatch(sp.owner);
            ctx.globalAlpha = sp.owner.endsWith("/index") ? 0.55 : 1;
            ctx.fillRect(x0, y + 1, Math.max(1, x1 - x0 - 1), BAR - 2);
            ctx.globalAlpha = 1;
          }
        }
        const y = 4 * (BAR + GAP) + 4;
        ctx.fillStyle = ink; ctx.fillText("palettes", 0, y + BAR / 2);
        ctx.fillStyle = line; ctx.fillRect(LABEL, y, width, BAR);
        for (const sp of palettes.all()) {
          ctx.fillStyle = swatch(sp.owner);
          ctx.fillRect(LABEL + sp.start / RECIPES[recipe].palettes * width, y + 1, Math.max(1, sp.size / RECIPES[recipe].palettes * width - 1), BAR - 2);
        }
      } });

    function show(result) {
      message.className = typeof result === "object" ? "dsw-refused" : "dsw-sm-message";
      message.textContent = typeof result === "object" ? result.refused : result;
    }

    const row = h("div", { class: "dsw-row" }, TEXTURES.map(t => {
      const tg = dsw.toggle({ label: t.label, onChange: on => {
        if (stopped) { tg.set(loaded[t.id]); return; }
        if (on) {
          const r = load(t);
          if (typeof r === "object") { tg.set(false); stopped = true; show(r); map.redraw(); return; }
          loaded[t.id] = true; show(r);
        } else { loaded[t.id] = false; show(unload(t)); }
        map.redraw();
      } });
      toggles[t.id] = tg;
      return tg;
    }));

    host.append(
      h("p", { class: "dsw-title", text: "Texture memory" }),
      dsw.choice({ label: "VRAM recipe", value: recipe,
        options: Object.keys(RECIPES).map(k => ({ value: k, label: k, title: RECIPES[k].title })),
        onChange: v => { recipe = v; reset(); show("The recipe changed, so texture memory starts empty."); map.redraw(); } }),
      row,
      h("div", { class: "dsw-row" }, h("button", { type: "button", text: "Start the game again",
        onclick: () => { reset(); show("Texture memory is empty again."); map.redraw(); } })),
      map,
      dsw.legend(TEXTURES.map(t => ({ label: `${t.label} ${dsw.size(texelBytes(t) + indexBytes(t))}`, swatch: `var(${t.swatch})` }))
        .concat([{ label: "free", swatch: null }])),
      message);
    reset();
    show("Put textures into the scene. Each is copied into texture memory when it arrives.");
  });
})();
