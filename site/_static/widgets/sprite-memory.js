// Sprite memory (onboarding chapter 5; rewritten from docs/learning/ds-video.html, section 3): one screen's
// sprite memory as 128-byte blocks, and sprites entering and leaving the scene. An image is copied
// in when the first sprite using it arrives and freed when the last one leaves, so a hundred
// bullets cost one image; all of an animation's frames go in together, in one run of blocks, the
// first free run that's long enough. Free memory in pieces can still be too small for a big
// image, and then the game stops with duality's message. Numbers: site/onboarding/numbers.md.
//
//     <div data-widget="sprite-memory"></div>

(function () {
  "use strict";

  const BLOCK = 128;
  // The images: size, colours (bits a pixel) and frames.
  const IMAGES = {
    hero:      { name: "hero", w: 32, h: 32, bits: 4, frames: 8, swatch: "--dsw-series-1" },
    coin:      { name: "coin", w: 16, h: 16, bits: 4, frames: 4, swatch: "--dsw-series-4" },
    bullet:    { name: "bullet", w: 8, h: 8, bits: 4, frames: 1, swatch: "--dsw-series-5" },
    explosion: { name: "explosion", w: 32, h: 32, bits: 8, frames: 12, swatch: "--dsw-series-2" },
    boss:      { name: "boss", w: 64, h: 64, bits: 8, frames: 4, swatch: "--dsw-series-7" },
  };
  const NODES = [
    { label: "Hero", image: "hero", sprites: 1 },
    { label: "Coins ×20", image: "coin", sprites: 20 },
    { label: "Bullets ×100", image: "bullet", sprites: 100 },
    { label: "Explosion", image: "explosion", sprites: 1 },
    { label: "Boss", image: "boss", sprites: 1 },
  ];
  const MEMORY = [
    { value: 128, label: "128 KB", title: "the 2D recipe" },
    { value: 64, label: "64 KB", title: "the 3D recipe, top screen" },
    { value: 16, label: "16 KB", title: "3DBigTextures and 3DAllVram, top screen" },
  ];
  const framesBytes = im => im.w * im.h * im.bits / 8;
  const blocksOf = im => Math.ceil(framesBytes(im) / BLOCK) * im.frames;

  dsw.define("sprite-memory", host => {
    const { h } = dsw;
    let kb = 16, blocks = [], users = {}, start = {}, inTree = NODES.map(() => false);
    const toggles = [];
    const sprites = dsw.counter({ label: "Sprite table entries", limit: 128 });
    const used = dsw.counter({ label: "Sprite memory", limit: 16 * 1024, format: dsw.size });
    const message = h("p", { class: "dsw-sm-message", "aria-live": "polite" });

    function reset() {
      blocks = new Array(kb * 1024 / BLOCK).fill(null);
      users = {}; start = {};
      inTree = NODES.map(() => false);
      toggles.forEach(t => t.set(false));
      message.textContent = "Put sprites in the scene. Each square is 128 bytes.";
    }

    // The first run of free blocks long enough, or -1.
    function firstFit(n) {
      for (let i = 0, run = 0; i < blocks.length; i++) {
        run = blocks[i] ? 0 : run + 1;
        if (run === n) return i - n + 1;
      }
      return -1;
    }

    function enter(node) {
      const im = IMAGES[node.image];
      if (users[node.image]) {
        users[node.image] += node.sprites;
        return node.label + " uses the " + im.name + " image, which is already there, so nothing is copied.";
      }
      const n = blocksOf(im), at = firstFit(n);
      if (at < 0) {
        const inUse = blocks.filter(Boolean).length * BLOCK;
        return { refused: 'duality stops the game: "sprite VRAM full (top screen): can\'t fit ' + im.frames + " frame" +
          (im.frames > 1 ? "s" : "") + " of " + im.w + "x" + im.h + " (" + Math.round(inUse / 1024) + " of " + kb + ' KB in use)".' +
          (blocks.length * BLOCK - inUse >= n * BLOCK ? " There's enough free memory in total, but not in one piece." : "") };
      }
      for (let j = 0; j < n; j++) blocks[at + j] = node.image;
      users[node.image] = node.sprites;
      start[node.image] = at;
      return "The " + im.name + " image is copied in: " + im.frames + " frame" + (im.frames > 1 ? "s" : "") + " of " +
        im.w + "x" + im.h + " at " + (im.bits === 4 ? "16" : "256") + " colours, " + dsw.size(n * BLOCK) + ", from block " + at + ".";
    }

    function leave(node) {
      const im = IMAGES[node.image];
      users[node.image] -= node.sprites;
      if (users[node.image] > 0) return node.label + " left, but the " + im.name + " image is still in use, so it stays.";
      for (let j = 0; j < blocks.length; j++) if (blocks[j] === node.image) blocks[j] = null;
      delete users[node.image];
      return "The last user of the " + im.name + " image left, so its " + dsw.size(blocksOf(im) * BLOCK) + " are free again.";
    }

    const grid = dsw.pixelCanvas({ width: 256, height: 64, maxScale: 3, label: "Sprite memory, block by block",
      draw(ctx) {
        const cols = 64, rows = blocks.length / cols, cw = 256 / cols, ch = Math.min(16, 64 / Math.max(rows, 1));
        ctx.fillStyle = dsw.colour(host, "--dsw-surface") || "#fff";
        ctx.fillRect(0, 0, 256, 64);
        blocks.forEach((b, i) => {
          const x = (i % cols) * cw, y = Math.floor(i / cols) * ch;
          ctx.fillStyle = b ? dsw.colour(host, IMAGES[b].swatch) : dsw.colour(host, "--dsw-line") || "#ccc";
          ctx.fillRect(x, y, cw - 1, ch - 1);
        });
      } });

    function update() {
      let count = 0;
      NODES.forEach((n, i) => { if (inTree[i]) count += n.sprites; });
      sprites.set(count);
      used.set(blocks.filter(Boolean).length * BLOCK, kb * 1024);
      grid.redraw();
    }

    function show(result) {
      message.className = typeof result === "object" ? "dsw-refused" : "dsw-sm-message";
      message.textContent = typeof result === "object" ? result.refused : result;
    }

    const nodeRow = h("div", { class: "dsw-row" }, NODES.map((node, i) => {
      const t = dsw.toggle({ label: node.label, onChange: on => {
        if (on) {
          const r = enter(node);
          if (typeof r === "object") { t.set(false); show(r); update(); return; }
          inTree[i] = true; show(r);
        } else { inTree[i] = false; show(leave(node)); }
        update();
      } });
      toggles.push(t);
      return t;
    }));

    host.append(
      h("p", { class: "dsw-title", text: "Sprite memory" }),
      dsw.choice({ label: "Sprite memory of the screen", value: kb, options: MEMORY,
        onChange: v => { kb = Number(v); reset(); update(); } }),
      nodeRow, sprites, used, grid,
      dsw.legend(Object.values(IMAGES).map(im => ({
        label: im.name + " " + dsw.size(blocksOf(im) * BLOCK), swatch: "var(" + im.swatch + ")" })).concat([{ label: "free", swatch: null }])),
      message);
    reset();
    update();
  });
})();
