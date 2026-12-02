// The widget kit's own demonstration (site/widget-kit.md): one of each part, for chapter
// authors to copy from. Not used by the course.

(function () {
  "use strict";
  dsw.define("kit-demo", host => {
    const { h } = dsw;

    // A counter against a limit, driven by a slider: sprites on one engine.
    const sprites = dsw.counter({ label: "Sprites on the main engine", limit: 128 });
    const count = dsw.slider({ label: "Sprites", min: 0, max: 160, value: 96, onInput: v => sprites.set(v) });
    sprites.set(96);

    // A pixel canvas: one 8x8 tile, 16 colours, drawn at a whole-number scale.
    let grid = true;
    const tile = dsw.pixelCanvas({ width: 8, height: 8, maxScale: 24, label: "An 8 by 8 tile",
      draw: (ctx, canvas) => {
        const img = canvas.pixels();
        for (let y = 0; y < 8; y++)
          for (let x = 0; x < 8; x++) {
            const i = (y * 8 + x) * 4, index = (x + y) % 16; // palette index 0-15
            const on = grid ? (x + y) % 2 : 1;
            img.data[i] = index * 16; img.data[i + 1] = 255 - index * 12; img.data[i + 2] = on ? 200 : 60; img.data[i + 3] = 255;
          }
        canvas.put(img);
      } });
    const checker = dsw.toggle({ label: "Checkerboard", checked: true, onChange: v => { grid = v; tile.redraw(); } });

    // A memory map with a legend: the sizes of VRAM's banks, not clickable.
    const map = dsw.memoryMap({ label: "Three blocks of memory" });
    map.update([
      { name: "A", bytes: 128 * 1024, swatch: "var(--dsw-series-1)" },
      { name: "E", bytes: 64 * 1024, swatch: "var(--dsw-series-2)" },
      { name: "F", bytes: 16 * 1024, swatch: null },
    ]);

    host.append(
      h("p", { class: "dsw-title", text: "The kit's parts" }),
      h("div", { class: "dsw-section" }, h("span", { class: "dsw-label", text: "Slider and counter" }), count, sprites),
      h("div", { class: "dsw-section" }, h("span", { class: "dsw-label", text: "Pixel canvas and toggle" }), checker, h("div", {}, tile)),
      h("div", { class: "dsw-section" }, h("span", { class: "dsw-label", text: "Memory map and legend" }), map,
        dsw.legend([{ label: "Used", swatch: "var(--dsw-series-1)" }, { label: "Also used", swatch: "var(--dsw-series-2)" }, { label: "Free", swatch: null }])));
  });
})();
