// The VRAM bank map (onboarding chapter 3; W-1's demonstration of the kit). Nine banks drawn to
// scale; the reader gives each a use from a menu of only the uses that bank allows, and sees
// what each engine and the 3D engine get. A choice the hardware can't do is refused with the
// reason. The rules are a copy of duality/platform/vram_recipe.cpp (ruleFor, placementOf,
// recipeProblem, assignVram): keep the two the same.
//
//     <div data-widget="vram-banks" data-recipe="2D"></div>
//
// data-recipe: the recipe shown first ("2D", "3D", "3DBigTextures", "3DAllVram"; default "2D").

(function () {
  "use strict";
  const KB = 1024;
  const LETTERS = "ABCDEFGHI";
  const BANK_BYTES = [128, 128, 128, 128, 64, 16, 16, 32, 16].map(k => k * KB);
  const [A, B, C, D, E, F, G, H, I] = [0, 1, 2, 3, 4, 5, 6, 7, 8];

  // The uses, by the names project.json uses, with the reader's words and a colour.
  const USES = {
    Off:                   { text: "Off (not used)", swatch: null },
    Cpu:                   { text: "CPU only (display capture)", swatch: "--dsw-neutral" },
    MainBg:                { text: "Main engine backgrounds", swatch: "--dsw-series-1" },
    MainSprites:           { text: "Main engine sprites", swatch: "--dsw-series-5" },
    SubBg:                 { text: "Sub engine backgrounds", swatch: "--dsw-series-2" },
    SubSprites:            { text: "Sub engine sprites", swatch: "--dsw-series-4" },
    Textures:              { text: "3D textures", swatch: "--dsw-series-3" },
    TexturePalettes:       { text: "3D texture palettes", swatch: "--dsw-series-6" },
    MainBgExtPalettes:     { text: "Main engine extended background palettes", swatch: "--dsw-series-7" },
    MainSpriteExtPalettes: { text: "Main engine extended sprite palettes", swatch: "--dsw-series-7" },
    SubBgExtPalettes:      { text: "Sub engine extended background palettes", swatch: "--dsw-series-7" },
    SubSpriteExtPalettes:  { text: "Sub engine extended sprite palettes", swatch: "--dsw-series-7" },
  };
  const USE_NAMES = Object.keys(USES);

  // What a bank allows: the largest offset of each use it can have (GBATEK, "DS Memory Control -
  // VRAM"); undefined: not allowed. Off and Cpu are allowed everywhere.
  function maxOffset(bank, use) {
    if (use === "Off" || use === "Cpu") return 0;
    const rules = {
      [A]: { MainBg: 3, MainSprites: 1, Textures: 3 },
      [B]: { MainBg: 3, MainSprites: 1, Textures: 3 },
      [C]: { MainBg: 3, Textures: 3, SubBg: 0 },
      [D]: { MainBg: 3, Textures: 3, SubSprites: 0 },
      [E]: { MainBg: 0, MainSprites: 0, TexturePalettes: 0, MainBgExtPalettes: 0 },
      [F]: { MainBg: 3, MainSprites: 3, TexturePalettes: 3, MainBgExtPalettes: 1, MainSpriteExtPalettes: 0 },
      [G]: { MainBg: 3, MainSprites: 3, TexturePalettes: 3, MainBgExtPalettes: 1, MainSpriteExtPalettes: 0 },
      [H]: { SubBg: 0, SubBgExtPalettes: 0 },
      [I]: { SubBg: 0, SubSprites: 0, SubSpriteExtPalettes: 0 },
    };
    return rules[bank][use];
  }
  const allowedUses = bank => USE_NAMES.filter(u => maxOffset(bank, u) !== undefined);

  // Where a bank sits in its use's memory: {start, length} in bytes; length 0 for Off and Cpu.
  function placement(bank, { use, offset: o }) {
    const small = (o & 1) * 16 * KB + (o >> 1) * 64 * KB; // F and G's 16 KB steps
    switch (use) {
      case "MainBg": return bank <= D ? [o * 128 * KB, 128 * KB] : bank === E ? [0, 64 * KB] : [small, 16 * KB];
      case "MainSprites": return bank <= B ? [(o & 1) * 128 * KB, 128 * KB] : bank === E ? [0, 64 * KB] : [small, 16 * KB];
      case "SubBg": return bank === C ? [0, 128 * KB] : bank === H ? [0, 32 * KB] : [32 * KB, 16 * KB];
      case "SubSprites": return bank === D ? [0, 128 * KB] : [0, 16 * KB];
      case "Textures": return [o * 128 * KB, 128 * KB];
      case "TexturePalettes": return bank === E ? [0, 64 * KB] : [((o & 1) + (o >> 1) * 4) * 16 * KB, 16 * KB];
      case "MainBgExtPalettes": return bank === E ? [0, 32 * KB] : [(o & 1) * 16 * KB, 16 * KB];
      case "MainSpriteExtPalettes": return [0, 8 * KB];
      case "SubBgExtPalettes": return [0, 32 * KB];
      case "SubSpriteExtPalettes": return [0, 8 * KB];
      default: return [0, 0];
    }
  }

  // The bytes of a use's memory mapped without a gap from its start, at most cap.
  function contiguous(recipe, use, cap = Infinity) {
    let end = 0;
    for (let grew = true; grew && end < cap;) {
      grew = false;
      recipe.forEach((s, b) => {
        if (s.use !== use) return;
        const [start, length] = placement(b, s);
        if (start === end && length > 0) { end += length; grew = true; }
      });
    }
    return Math.min(end, cap);
  }
  const has = (recipe, use) => recipe.some(s => s.use === use);

  // Why the recipe can't be used, or null (recipeProblem).
  function problem(recipe) {
    for (let b = 0; b < 9; b++) {
      const s = recipe[b], max = maxOffset(b, s.use);
      if (max === undefined)
        return `bank ${LETTERS[b]} can't be ${s.use} (it can be ${allowedUses(b).join(", ")})`;
      if (s.offset > max) return `bank ${LETTERS[b]} takes offsets 0-${max} for ${s.use}, not ${s.offset}`;
    }
    for (let a = 0; a < 9; a++)
      for (let b = a + 1; b < 9; b++) {
        if (recipe[a].use !== recipe[b].use) continue;
        const [p, pl] = placement(a, recipe[a]), [q, ql] = placement(b, recipe[b]);
        if (pl > 0 && ql > 0 && p < q + ql && q < p + pl)
          return `banks ${LETTERS[a]} and ${LETTERS[b]} would both be the same part of ${USES[recipe[a].use].text.toLowerCase()}; give one a different offset`;
      }
    if (has(recipe, "Textures") && !has(recipe, "TexturePalettes"))
      return "3D textures need a bank for 3D texture palettes (E, F or G); give one that use first";
    for (const u of ["MainBg", "MainSprites", "SubBg", "SubSprites"])
      if (has(recipe, u) && contiguous(recipe, u) === 0)
        return `${USES[u].text.toLowerCase()} must start at offset 0, because the hardware counts tiles from there`;
    return null;
  }

  // What the recipe gives (assignVram).
  function assign(recipe) {
    const bgExtSlots = (b, s) => s.use === "MainBgExtPalettes" ? (b === E ? 0xF : (s.offset & 1) ? 0xC : 0x3)
      : s.use === "SubBgExtPalettes" ? 0xF : 0;
    const out = {
      main: { bg: contiguous(recipe, "MainBg", 128 * KB), sprites: contiguous(recipe, "MainSprites", 128 * KB),
              bgExt: 0, spriteExt: has(recipe, "MainSpriteExtPalettes") },
      sub: { bg: contiguous(recipe, "SubBg", 128 * KB), sprites: contiguous(recipe, "SubSprites", 128 * KB),
             bgExt: 0, spriteExt: has(recipe, "SubSpriteExtPalettes") },
      textureSlots: [], texturePalettes: contiguous(recipe, "TexturePalettes", 96 * KB), unused: 0,
    };
    recipe.forEach((s, b) => {
      if (s.use === "SubBgExtPalettes") out.sub.bgExt |= bgExtSlots(b, s);
      else out.main.bgExt |= bgExtSlots(b, s);
      if (s.use === "Textures") out.textureSlots.push(s.offset);
      if (s.use === "Off") out.unused += BANK_BYTES[b];
    });
    out.textureSlots.sort();
    return out;
  }

  // The built-in recipes (VramRecipe::twoD() ...), bank A first.
  const u = (use, offset = 0) => ({ use, offset });
  const BUILT_IN = {
    "2D": [u("MainSprites"), u("MainBg"), u("SubBg"), u("SubSprites"), u("Off"), u("MainSpriteExtPalettes"),
           u("MainBgExtPalettes", 1), u("SubBgExtPalettes"), u("SubSpriteExtPalettes")],
    "3D": [u("Textures"), u("MainBg"), u("SubBg"), u("SubSprites"), u("MainSprites"), u("MainSpriteExtPalettes"),
           u("TexturePalettes"), u("SubBgExtPalettes"), u("SubSpriteExtPalettes")],
    "3DBigTextures": [u("Textures"), u("Textures", 1), u("SubBg"), u("SubSprites"), u("MainBg"), u("MainSprites"),
                      u("TexturePalettes"), u("SubBgExtPalettes"), u("SubSpriteExtPalettes")],
    "3DAllVram": [u("Textures"), u("Textures", 1), u("Textures", 2), u("Textures", 3), u("TexturePalettes"),
                  u("MainBg"), u("MainSprites"), u("SubBg"), u("SubSprites")],
  };
  const same = (r, s) => r.every((x, i) => x.use === s[i].use && x.offset === s[i].offset);
  const builtInName = recipe => Object.keys(BUILT_IN).find(n => same(BUILT_IN[n], recipe)) || null;

  // The project.json line for a recipe (vramRecipeJson).
  function settingText(recipe) {
    const name = builtInName(recipe);
    if (name) return `"vramRecipe": "${name}"`;
    const entries = recipe.map((s, b) => s.use === "Off" ? null : `"${LETTERS[b]}": "${s.use}${s.offset ? " " + s.offset : ""}"`)
      .filter(Boolean);
    return `"vramRecipe": { ${entries.join(", ")} }`;
  }

  dsw.define("vram-banks", (host, options) => {
    const { h, size } = dsw;
    let recipe = (BUILT_IN[options.recipe] || BUILT_IN["2D"]).map(s => ({ ...s }));
    let selected = 0, refusal = null;
    const swatch = use => USES[use].swatch ? `var(${USES[use].swatch})` : null;

    const presets = dsw.choice({ label: "Recipe:", value: builtInName(recipe),
      options: Object.keys(BUILT_IN).map(n => ({ value: n, label: n })),
      onChange: name => { recipe = BUILT_IN[name].map(s => ({ ...s })); refusal = null; render(); } });
    const own = h("span", { class: "dsw-small" });
    const map = dsw.memoryMap({ label: "The nine VRAM banks, A to I, drawn to scale",
      onSelect: i => { selected = i; refusal = null; render(); } });
    const legendHost = h("div");
    const bankPanel = h("div", { class: "dsw-card" });
    const gets = h("div", { class: "dsw-grid" });
    const setting = h("pre");

    host.append(
      h("div", { class: "dsw-row" }, presets, own),
      h("div", { class: "dsw-section" }, h("span", { class: "dsw-label", text: "Banks (click one)" }), map, legendHost),
      h("div", { class: "dsw-section" }, bankPanel),
      h("div", { class: "dsw-section" }, h("span", { class: "dsw-label", text: "What each part gets" }), gets),
      h("div", { class: "dsw-section" }, h("span", { class: "dsw-label", text: "The setting (project.json)" }), setting));

    // Try a new setting for the selected bank; keep it only if the hardware allows the result.
    function attempt(use, offset) {
      const next = recipe.map(s => ({ ...s }));
      const tries = offset !== undefined ? [offset] : [...Array((maxOffset(selected, use) || 0) + 1).keys()];
      if (use === recipe[selected].use && offset === undefined) tries.unshift(recipe[selected].offset);
      let first = null;
      for (const o of tries) {
        next[selected] = { use, offset: o };
        const why = problem(next);
        if (!why) { recipe = next; refusal = null; return render(); }
        first = first || why;
      }
      refusal = first;
      render();
    }

    function renderBank() {
      const s = recipe[selected], b = selected;
      bankPanel.textContent = "";
      bankPanel.append(h("h4", { text: `Bank ${LETTERS[b]}, ${size(BANK_BYTES[b])}` }));
      bankPanel.append(dsw.choice({ label: "Use:", value: s.use,
        options: allowedUses(b).map(use => ({ value: use, label: USES[use].text, title: use })),
        onChange: use => attempt(use) }));
      const max = maxOffset(b, s.use);
      if (max > 0)
        bankPanel.append(h("div", { class: "dsw-section" }, dsw.choice({ label: "Offset (where in that memory it sits):",
          value: s.offset, options: [...Array(max + 1).keys()].map(o => ({ value: o, label: String(o) })),
          onChange: o => attempt(s.use, Number(o)) })));
      const others = USE_NAMES.length - allowedUses(b).length;
      bankPanel.append(h("p", { class: "dsw-small", text: `The menu lists the ${allowedUses(b).length} uses bank ${LETTERS[b]} allows; the other ${others} are wired to other banks.` }));
      if (refusal) bankPanel.append(h("div", { class: "dsw-refused", text: refusal }));
    }

    function yesNo(ok, text) { return h("div", { class: ok ? "dsw-yes" : "dsw-no", text }); }
    function layers(mask) {
      const list = [0, 1, 2, 3].filter(i => mask >> i & 1).map(i => "BG" + i);
      return list.length ? list.join(", ") : "none";
    }
    function engineCard(title, e) {
      const bg = dsw.counter({ label: "Backgrounds", limit: 128 * KB, format: size });
      const sprites = dsw.counter({ label: "Sprites", limit: 128 * KB, format: size });
      bg.set(e.bg); sprites.set(e.sprites);
      return h("div", { class: "dsw-card" }, h("h4", { text: title }), bg, sprites,
        yesNo(e.bgExt, e.bgExt ? "Image layers (their own 256-colour palettes) on " + layers(e.bgExt)
          : "No Image layers (no bank for their palettes)"),
        yesNo(e.spriteExt, e.spriteExt ? "256-colour sprites with their own palettes"
          : "No 256-colour sprites with their own palettes"));
    }

    function render() {
      presets.set(builtInName(recipe));
      own.textContent = builtInName(recipe) ? "" : "your own recipe";
      map.update(recipe.map((s, b) => ({ name: LETTERS[b], bytes: BANK_BYTES[b], swatch: swatch(s.use),
        title: `Bank ${LETTERS[b]}: ${USES[s.use].text}` + (s.offset ? `, offset ${s.offset}` : ""),
        note: s.use === "Textures" ? "slot " + s.offset : null })));
      map.select(selected);

      const shown = USE_NAMES.filter(use => recipe.some(s => s.use === use));
      const groups = new Map();
      for (const use of shown) {
        const key = USES[use].swatch || "none";
        const label = USES[use].swatch === "--dsw-series-7" ? "Extended palettes" : USES[use].text;
        if (!groups.has(key)) groups.set(key, { label, swatch: swatch(use) });
      }
      legendHost.textContent = "";
      legendHost.append(dsw.legend([...groups.values()]));

      renderBank();

      const a = assign(recipe);
      const tex = dsw.counter({ label: "Textures", limit: 512 * KB, format: size });
      tex.set(a.textureSlots.length * 128 * KB);
      const pal = dsw.counter({ label: "Texture palettes", limit: 96 * KB, format: size });
      pal.set(a.texturePalettes);
      gets.textContent = "";
      gets.append(engineCard("Main engine", a.main), engineCard("Sub engine", a.sub),
        h("div", { class: "dsw-card" }, h("h4", { text: "3D engine (draws through the main engine)" }), tex, pal,
          a.textureSlots.length ? h("div", { class: "dsw-small", text: (a.textureSlots.length > 1 ? "Texture slots " : "Texture slot ") +
            a.textureSlots.join(", ") + (a.textureSlots.includes(1) && (a.textureSlots.includes(0) || a.textureSlots.includes(2))
              ? ", so compressed 4x4 textures are possible (they need slot 1 and slot 0 or 2)."
              : ", so no compressed 4x4 textures (they need slot 1 and slot 0 or 2).") })
            : yesNo(false, "No 3D, because no bank holds textures"),
          a.unused ? h("div", { class: "dsw-small", text: size(a.unused) + " of VRAM unused (banks set to Off)" }) : null));
      setting.textContent = settingText(recipe);
    }

    render();
  });
})();
