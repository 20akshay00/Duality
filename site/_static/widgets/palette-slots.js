// Palette slots (onboarding chapter 6): one screen's 16 palettes for 16-colour sprites, filled the
// way duality fills them (render/textures/sprite_palettes.h, render/2d/palette_tints.h). Each image with its own
// colours takes a slot when its first sprite appears; images with identical colours would share
// one. A tinted sprite (modulate) can't change its image's shared palette, so it gets a tinted copy
// in a slot of its own, shared by sprites with the same image and tint. When no slot is free, a
// tinted enemy is drawn untinted (duality counts it), and a new image stops the game with duality's
// message. Slots stay with whoever took them first. Numbers: site/onboarding/numbers.md.
//
//     <div data-widget="palette-slots"></div>

(function () {
  "use strict";

  const SLOTS = 16, MAX_ENEMIES = 28;
  const ROWS = [
    ".......77.......",
    "........1.......",
    ".....111111.....",
    "....12222221....",
    "...1222222221...",
    "..122552255221..",
    "..122562256221..",
    "..122222222221..",
    "..123222222321..",
    "..12234894893221",
    "...123894894321.",
    "...1233333321...",
    "....11333311....",
    "....131..131....",
    "...1331..1331...",
    "...1111..1111...",
  ];
  const PIXELS = ROWS.map(r => r.padEnd(16, ".").split("").map(c => c === "." ? 0 : Number(c)));
  const COIN = [
    "..1111..",
    ".122221.",
    "12233221",
    "12322321",
    "12322321",
    "12233221",
    ".122221.",
    "..1111..",
  ].map(r => r.split("").map(c => c === "." ? 0 : Number(c)));

  const rgb = hex => [16, 8, 0].map(s => (parseInt(hex.slice(1), 16) >> s) & 255);
  const toDs = c => c.map(v => Math.round(Math.floor((v * 31 + 127) / 255) * 255 / 31));
  const css = c => "rgb(" + toDs(c).join(",") + ")";

  // A creature's palette from its body colour (entries 1-9 of the enemy image).
  function creaturePalette(body) {
    const b = rgb(body), mix = (c, t, k) => c.map((v, i) => Math.round(v + (t[i] - v) * k));
    const white = [255, 255, 255], black = [0, 0, 0];
    return [null, [27, 21, 48], b, mix(b, black, 0.35), mix(b, white, 0.55), [242, 242, 242], [16, 16, 26],
      [255, 210, 63], mix(b, white, 0.75), mix(b, white, 0.3)];
  }
  const HERO = creaturePalette("#3b8fd8");
  const ENEMY = creaturePalette("#3fa34d");
  const COIN_PALETTE = [null, [120, 70, 10], [255, 196, 40], [255, 240, 150]];
  const KINDS = ["#a05cd0", "#d08a3c", "#c84070", "#40b0b0", "#8a8a40", "#d06060", "#6070e0", "#b0b0c0",
    "#60c080", "#e0a0c0", "#7a5030", "#30a0e0", "#c0c040", "#905090"];

  // Tints: modulate colours, white = untinted. Spread round the colour wheel.
  function tintColour(i) {
    const hue = (i * 137.5) % 360, s = 0.75, l = 0.62;
    const f = n => { const k = (n + hue / 30) % 12; return l - s * Math.min(l, 1 - l) * Math.max(-1, Math.min(k - 3, 9 - k, 1)); };
    return [f(0), f(8), f(4)].map(v => Math.round(v * 255));
  }
  const TEAM = [[255, 110, 100], [110, 150, 255]];
  const tinted = (palette, tint) => palette.map(c => c && c.map((v, i) => Math.round(v * tint[i] / 255)));

  dsw.define("palette-slots", host => {
    const { h } = dsw;
    let things, slots, sharedTints, message;
    const caption = h("p", { "aria-live": "polite" });
    const used = dsw.counter({ label: "16-colour palettes on this screen", limit: SLOTS });

    function reset() {
      // Slots taken by images: the hero, the coins, the enemy image.
      slots = [{ name: "hero", palette: HERO }, { name: "coin", palette: COIN_PALETTE }, { name: "enemy", palette: ENEMY }];
      while (slots.length < SLOTS) slots.push(null);
      things = [{ kind: "enemy", tint: null }];
      message = { text: "The hero, the coins and the enemy image each have their own colours, so they take three of the 16 palettes. Add enemies." };
      frame();
    }

    function freeSlot() { return slots.indexOf(null); }

    // One frame of the renderer: copies nobody uses are freed, then each tinted enemy, front first,
    // finds a copy with its tint or takes a free slot; with none free it's drawn untinted.
    function frame() {
      for (let s = 0; s < SLOTS; s++) {
        const slot = slots[s];
        if (slot && slot.tint && !things.some(t => t.tint && t.tint.join() === slot.tint.join())) slots[s] = null;
      }
      for (const t of things) {
        t.drawnWith = null;
        if (t.kind === "creature") { t.drawnWith = t.palette; continue; }
        if (!t.tint) { t.drawnWith = ENEMY; t.leftOut = false; continue; }
        let s = slots.findIndex(x => x && x.tint && x.tint.join() === t.tint.join());
        if (s < 0) {
          s = freeSlot();
          if (s >= 0) slots[s] = { name: "enemy, tinted", tint: t.tint, palette: tinted(ENEMY, t.tint) };
        }
        t.leftOut = s < 0;
        t.drawnWith = s < 0 ? ENEMY : slots[s].palette;
      }
      update();
    }

    function addTinted() {
      if (things.length >= MAX_ENEMIES) return say("The screen is full of enemies; remove some first.");
      const n = things.filter(t => t.tint).length;
      const tint = teams ? TEAM[n % 2] : tintColour(n);
      things.push({ kind: "enemy", tint });
      frame();
      const last = things[things.length - 1];
      say(last.leftOut ?
        "This enemy needs a copy of the enemy palette in its own tint, but all 16 palettes are taken. duality draws it untinted, in the image's green, and the resource monitor counts it." :
        teams && n >= 2 ? "This enemy's tint is one the screen already has a copy of, so it shares that copy and takes no new palette." :
        "A new tint, so duality makes a tinted copy of the enemy palette in a free slot.");
    }

    function addCreature() {
      if (things.length >= MAX_ENEMIES) return say("The screen is full of enemies; remove some first.");
      const k = things.filter(t => t.kind === "creature").length;
      const s = freeSlot();
      if (s < 0) {
        return say('duality stops the game: "no free 4bpp sprite palette on the top screen: 16 textures with different colours are shown".', true);
      }
      const palette = creaturePalette(KINDS[k % KINDS.length]);
      slots[s] = { name: "creature " + (k + 1), palette };
      things.push({ kind: "creature", palette, slot: s });
      frame();
      say("A new image with colours of its own takes a palette as soon as its first sprite appears.");
    }

    function remove() {
      const t = things.pop();
      if (!t) return;
      if (t.kind === "creature") slots[t.slot] = null;
      frame();
      say("Removed. A palette nobody uses any more is free from the next frame, and an untinted enemy waiting for one gets it.");
    }

    function say(text, refused) { message = { text, refused }; update(); }

    const view = dsw.pixelCanvas({ width: 256, height: 128, maxScale: 2, label: "The top screen",
      draw(ctx) {
        ctx.fillStyle = "#14121e";
        ctx.fillRect(0, 0, 256, 128);
        const sprite = (map, palette, x0, y0) => map.forEach((row, y) => row.forEach((p, x) => {
          if (!p) return;
          ctx.fillStyle = css(palette[p]);
          ctx.fillRect(x0 + x, y0 + y, 1, 1);
        }));
        sprite(PIXELS, HERO, 12, 56);
        for (let i = 0; i < 4; i++) sprite(COIN, COIN_PALETTE, 12 + i * 12, 16);
        things.forEach((t, i) => sprite(PIXELS, t.drawnWith, 56 + (i % 7) * 28, 10 + Math.floor(i / 7) * 28));
      } });

    const slotGrid = h("div", { class: "dsw-ps-slots", role: "list", "aria-label": "The screen's 16 palettes" });

    function update() {
      used.set(slots.filter(Boolean).length);
      slotGrid.textContent = "";
      slots.forEach((s, i) => {
        const strip = s ? [2, 3, 4].map(e => h("i", { "--swatch": css(s.palette[e] || s.palette[1]) })) : [];
        slotGrid.append(h("div", { class: "dsw-ps-slot" + (s ? "" : " free"), role: "listitem" },
          h("small", { text: String(i) }), h("span", { class: "dsw-ps-strip" }, strip),
          h("span", { text: s ? s.name : "free" })));
      });
      const left = things.filter(t => t.leftOut).length;
      caption.className = message.refused ? "dsw-refused" : "";
      caption.textContent = message.text + (left && !message.refused ? " Drawn untinted now: " + left + "." : "");
      view.redraw();
    }

    let teams = false;
    host.append(
      h("p", { class: "dsw-title", text: "Palette slots" }),
      view,
      h("div", { class: "dsw-row dsw-section" },
        h("button", { type: "button", text: "Add a tinted enemy", onclick: addTinted }),
        h("button", { type: "button", text: "Add a new kind of creature", onclick: addCreature }),
        h("button", { type: "button", text: "Remove the last", onclick: remove }),
        h("button", { type: "button", text: "Start again", onclick: reset })),
      dsw.choice({ label: "Tints", value: "own", options: [
        { value: "own", label: "a new one for each enemy" }, { value: "teams", label: "two teams, red and blue" }],
        onChange: v => { teams = v === "teams"; reset(); } }),
      used, slotGrid, caption);
    reset();
  });
})();
