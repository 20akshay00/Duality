// Who's in front (onboarding chapter 7): a top-down scene drawn pixel by pixel the way a 2D engine
// picks what's in front. The grass (and the trunks, unless they're sprites) is the Back layer, the
// treetops the Front layer, the character a sprite whose priority comes from its zIndex against the
// layers', as duality's renderer gives it (nodes/servers/renderer.cpp: 1 in front of both layers, 2
// between, 3 behind both; the Front layer has priority 1 and the Back layer 2, display_state.h).
//
// Per pixel, as the hardware does it: the frontmost sprite pixel goes by sprite table order alone,
// then that pixel's priority is compared with the layers' (lower is in front; at a tie a sprite is
// in front of a layer, and BG2 of BG3). A whole layer has one priority, so the character can't be
// behind one trunk and in front of the grass unless the trunks are sprites, sorted by their feet.
//
//     <div data-widget="layer-order"></div>

(function () {
  "use strict";

  const W = 256, H = 128;
  const TREES = [{ x: 72, base: 84 }, { x: 190, base: 108 }]; // trunk centre, foot of the trunk
  const TRUNK_W = 10, TRUNK_H = 26, CROWN_R = 20, CROWN_UP = 44;
  const PERSON = [
    "....1111....",
    "...122221...",
    "...122221...",
    "...133331...",
    "....1331....",
    "..11444411..",
    ".1444444441.",
    ".1414444141.",
    ".1414444141.",
    ".1314444131.",
    "...144441...",
    "...155551...",
    "...151151...",
    "...151151...",
    "...151151...",
    "...11..11...",
  ];
  const PERSON_COLOURS = { 1: [4, 4, 8], 2: [22, 14, 6], 3: [29, 22, 17], 4: [6, 12, 28], 5: [8, 8, 12] };
  const PERSON_X = 72; // in line with the first trunk

  const to8 = c => (c << 3) | (c >> 2); // a 5-bit DS level to 8 bits

  function grass(x, y) {
    const n = ((x * 73856093) ^ (y * 19349663)) >>> 0;
    return n % 23 === 0 ? [9, 19, 7] : n % 7 === 0 ? [7, 17, 6] : [8, 18, 7];
  }
  function trunkAt(x, y) {
    for (const t of TREES)
      if (Math.abs(x + 0.5 - t.x) < TRUNK_W / 2 && y < t.base && y >= t.base - TRUNK_H)
        return Math.abs(x + 0.5 - t.x) > TRUNK_W / 2 - 2 ? [11, 6, 3] : [16, 9, 4];
    return null;
  }
  function crownAt(x, y) {
    for (const t of TREES) {
      const dx = x + 0.5 - t.x, dy = y + 0.5 - (t.base - CROWN_UP), d = Math.hypot(dx, dy);
      if (d < CROWN_R) return d > CROWN_R - 2.5 ? [3, 11, 4] : ((x + y) % 5 === 0 ? [7, 20, 7] : [5, 16, 5]);
    }
    return null;
  }

  dsw.define("layer-order", host => {
    const { h } = dsw;
    let arrangement = "layer", feet = 76;

    // The sprites in table order (entry 0 first, in front), each with its priority.
    function sprites() {
      const person = { name: "character", feet, priority: { layer: 2, behind: 3, front: 1, ysort: 2 }[arrangement],
        pixel(x, y) {
          const px = x - (PERSON_X - 6), py = y - (feet - 16);
          if (px < 0 || px >= 12 || py < 0 || py >= 16) return null;
          const c = PERSON[py][px];
          return c === "." ? null : PERSON_COLOURS[c];
        } };
      if (arrangement !== "ysort") return [person];
      const trunks = TREES.map(t => ({ name: "trunk", feet: t.base, priority: 2,
        pixel(x, y) { const c = trunkAt(x, y); return c && Math.abs(x + 0.5 - t.x) < TRUNK_W / 2 && y >= t.base - TRUNK_H ? c : null; } }));
      // y-sort: lower on the screen is in front, so it goes earlier in the table.
      return [person, ...trunks].sort((a, b) => b.feet - a.feet);
    }

    const view = dsw.pixelCanvas({ width: W, height: H, maxScale: 3, label: "A path between two trees, seen from above",
      draw() {
        const img = view.pixels(), list = sprites();
        for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
          // The frontmost sprite pixel, by table order only.
          let sprite = null, spritePriority = 4;
          for (const s of list) { const c = s.pixel(x, y); if (c) { sprite = c; spritePriority = s.priority; break; } }
          const front = crownAt(x, y);                                    // Front layer, priority 1
          const back = (arrangement !== "ysort" && trunkAt(x, y)) || grass(x, y); // Back layer, priority 2
          let c;
          if (sprite && spritePriority <= 1) c = sprite;
          else if (front) c = front;
          else if (sprite && spritePriority <= 2) c = sprite;
          else c = back; // the grass is opaque: a sprite at priority 3 never shows
          const o = (y * W + x) * 4;
          img.data[o] = to8(c[0]); img.data[o + 1] = to8(c[1]); img.data[o + 2] = to8(c[2]); img.data[o + 3] = 255;
        }
        view.put(img);
      } });

    const caption = h("p", { "aria-live": "polite" });
    const order = h("p", { class: "dsw-small" });

    function update() {
      const t = TREES[0];
      const touchesTrunk = feet > t.base - TRUNK_H && feet - 16 < t.base;
      const behindTrunk = feet < t.base;
      let text;
      if (arrangement === "behind")
        text = "The character's zIndex is below the Back layer's, so its priority is 3, behind the grass, and the grass covers every pixel. Nothing of it shows.";
      else if (arrangement === "front")
        text = "The character's zIndex is above the Front layer's, so its priority is 1 and it's drawn over the treetop too, as if it were flying.";
      else if (arrangement === "ysort")
        text = touchesTrunk ? (behindTrunk ? "The trunks are sprites now, sorted by their feet like the character, so its feet being above the trunk's puts it behind the trunk." :
          "Its feet are below the trunk's, so the sort puts it in front. The treetop is still on the Front layer and covers both.") :
          "The trunks are sprites now, each sorted against the character by where its feet are. Walk past the left tree.";
      else
        text = touchesTrunk ? (behindTrunk ? "Wrong: its feet are above the trunk's foot, so it stands behind the tree, but the trunk is part of the Back layer, which has one priority, and the character is in front of all of it." :
          "Right, by luck: its feet are below the trunk's, so in front of the trunk is where it belongs.") :
          "The character is between the layers, priority 2: in front of the grass, behind the treetops. Walk it up past the left trunk.";
      caption.textContent = text;
      order.textContent = "Front to back: " + {
        layer: "Front layer (treetops, 1), character (2), Back layer (grass and trunks, 2)",
        behind: "Front layer (treetops, 1), Back layer (grass and trunks, 2), character (3)",
        front: "character (1), Front layer (treetops, 1), Back layer (grass and trunks, 2)",
        ysort: "Front layer (treetops, 1), then the character and the trunks (all 2) in table order, then the grass (2)",
      }[arrangement] + ". At a tie a sprite is in front of a layer.";
      view.redraw();
    }

    host.append(
      h("p", { class: "dsw-title", text: "Who's in front" }),
      view,
      h("div", { class: "dsw-section" },
        dsw.slider({ label: "Walk", min: 24, max: 124, value: feet, format: v => "feet at y " + v,
          onInput: v => { feet = v; update(); } })),
      h("div", { class: "dsw-section" },
        dsw.choice({ label: "The character's zIndex", value: arrangement, options: [
          { value: "layer", label: "between the layers" },
          { value: "behind", label: "below the Back layer" },
          { value: "front", label: "above the Front layer" },
          { value: "ysort", label: "between, trunks as y-sorted sprites" }],
          onChange: v => { arrangement = v; update(); } })),
      order, caption);
    update();
  });
})();
