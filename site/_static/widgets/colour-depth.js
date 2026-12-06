// Colour depth (onboarding chapter 6): a picture as drawn (8 bits a channel, as an art program
// saves it) beside the same picture on the DS (5 bits a channel, rounded the way the art converter
// rounds, duality/asset_pipeline/art/art_converter.cpp toRgb15). A dark sky gradient turns into bands; a ball
// shaded with close shades loses shades, because neighbours round to the same DS colour. The
// contrast slider spreads the colours apart. Numbers: site/onboarding/numbers.md, "Colour and
// compositing".
//
//     <div data-widget="colour-depth"></div>

(function () {
  "use strict";

  const W = 120, H = 96, GAP = 8;
  const five = v => Math.floor((v * 31 + 127) / 255);
  const toDs = rgb => rgb.map(v => Math.round(five(v) * 255 / 31));
  const key = rgb => rgb.join(",");

  // The pictures: each gives the colour of pixel (x, y) as drawn, at a contrast of 1 to 16.
  const PICTURES = {
    sky: {
      label: "Night sky",
      colour(x, y, contrast) {
        const t = y / (H - 1), span = contrast * 6;
        return [Math.round(12 + t * span * 0.3), Math.round(18 + t * span * 0.5), Math.round(40 + t * span)];
      },
    },
    ball: {
      label: "Shaded ball",
      colour(x, y, contrast) {
        const dx = x - W / 2, dy = y - H / 2, r = 40;
        if (dx * dx + dy * dy > r * r) return [24, 22, 36];
        // Six shades, by distance from a light at the upper left.
        const lx = dx + 14, ly = dy + 14;
        const shade = Math.min(5, Math.floor(Math.sqrt(lx * lx + ly * ly) / 10));
        const k = 5 - shade;
        return [70 + k * contrast, 120 + Math.round(k * contrast * 1.4), 72 + k * contrast];
      },
    },
  };

  dsw.define("colour-depth", host => {
    const { h } = dsw;
    let picture = "sky", contrast = 4;
    const caption = h("p", { "aria-live": "polite" });

    const view = dsw.pixelCanvas({ width: 2 * W + GAP, height: H, maxScale: 3,
      label: "The picture as drawn, left, and on the DS, right",
      draw(ctx) {
        const img = view.pixels(), drawn = new Set(), shown = new Set();
        const pic = PICTURES[picture];
        for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
          const c = pic.colour(x, y, contrast), d = toDs(c);
          drawn.add(key(c));
          shown.add(key(d));
          put(img, x, y, c);
          put(img, W + GAP + x, y, d);
        }
        for (let y = 0; y < H; y++) for (let x = W; x < W + GAP; x++) put(img, x, y, [0, 0, 0]);
        view.put(img);
        const lost = drawn.size - shown.size;
        caption.textContent = picture === "sky" ?
          "As drawn the sky has " + drawn.size + " colours, a new one every few lines. On the DS it has " +
          shown.size + ", so it falls into " + shown.size + " bands." :
          "As drawn the ball has 6 shades on a dark background. On the DS " +
          (lost === 0 ? "all 6 survive." : "only " + (6 - lost) + " are left, because neighbouring shades rounded to " +
          "the same colour and the edges between them are gone.");
      } });

    function put(img, x, y, rgb) {
      const i = (y * img.width + x) * 4;
      img.data[i] = rgb[0]; img.data[i + 1] = rgb[1]; img.data[i + 2] = rgb[2]; img.data[i + 3] = 255;
    }

    host.append(
      h("p", { class: "dsw-title", text: "8 bits a channel, then 5" }),
      dsw.choice({ label: "Picture", value: picture,
        options: Object.entries(PICTURES).map(([value, p]) => ({ value, label: p.label })),
        onChange: v => { picture = v; view.redraw(); } }),
      dsw.slider({ label: "Contrast", min: 1, max: 16, value: contrast, onInput: v => { contrast = v; view.redraw(); } }),
      h("div", { class: "dsw-section" }, view),
      h("div", { class: "dsw-row dsw-small dsw-cd-labels" },
        h("span", { text: "As drawn: 256 levels a channel" }), h("span", { text: "On the DS: 32 levels a channel" })),
      caption);
  });
})();
