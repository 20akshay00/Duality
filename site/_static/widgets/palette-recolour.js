// Palette recolouring (onboarding chapter 6; rewritten from docs/learning/ds-video.html, section 4): four
// enemies drawn from one 16-colour image. Their pixels hold palette entry numbers, never colours,
// so changing an entry recolours every pixel holding that number, on every enemy that uses the
// palette, without touching a pixel: one 2-byte write per entry. The buttons are the classic tricks
// (a flash, team colours, a palette cycle). With "Right two have a copy" the right pair use a copy
// of the palette (a second palette slot), so changes reach only the left pair. Colours are shown
// rounded to the DS's 15 bits. Numbers: site/onboarding/numbers.md, "Colour and compositing".
//
//     <div data-widget="palette-recolour"></div>

(function () {
  "use strict";

  // The enemy, 16x16, as palette entries (0 transparent). Entries 4, 8 and 9 are the belly's
  // stripes, which the cycle turns round.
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
  const START = [null, "#1b1530", "#3fa34d", "#2a6e3a", "#b5e07a", "#f2f2f2", "#10101a", "#ffd23f",
    "#e0f5a0", "#7cc050"];
  const TEAMS = {
    red: { 2: "#c8413b", 3: "#84282c", 4: "#f2a07a", 8: "#ffd0b0", 9: "#d87060" },
    blue: { 2: "#3b6fc8", 3: "#283f84", 4: "#7ac0f2", 8: "#c0e8ff", 9: "#5090d0" },
  };
  const NAMES = [null, "outline", "body", "shade", "belly", "eyes", "pupils", "antenna", "belly, light",
    "belly, dark"];
  const CYCLE = [4, 8, 9];

  // A colour as the DS shows it: each channel rounded to 5 bits (as the art converter does) and
  // back to 8 for the screen.
  function ds(hex) {
    const v = parseInt(hex.slice(1), 16), out = [];
    for (const shift of [16, 8, 0]) {
      const five = Math.floor((((v >> shift) & 255) * 31 + 127) / 255);
      out.push(Math.round(five * 255 / 31));
    }
    return out;
  }
  const css = rgb => "rgb(" + rgb.join(",") + ")";
  const hexOf = rgb => "#" + rgb.map(c => c.toString(16).padStart(2, "0")).join("");

  // How many of the four enemies' pixels hold entry i.
  const USES = [];
  for (const row of PIXELS) for (const p of row) USES[p] = (USES[p] || 0) + 1;

  dsw.define("palette-recolour", host => {
    const { h } = dsw;
    let shared = START.slice(), copy = START.slice(), copied = false, flashing = false, cycling = null;
    const caption = h("p", { "aria-live": "polite" });

    const view = dsw.pixelCanvas({ width: 104, height: 24, maxScale: 5, label: "Four enemies drawn from one palette",
      draw(ctx) {
        ctx.fillStyle = "#1a1c2c";
        ctx.fillRect(0, 0, 104, 24);
        for (let e = 0; e < 4; e++) {
          const palette = copied && e >= 2 ? copy : shared;
          PIXELS.forEach((row, y) => row.forEach((p, x) => {
            if (!p) return;
            ctx.fillStyle = css(ds(flashing && !(copied && e >= 2) ? "#ffffff" : palette[p]));
            ctx.fillRect(8 + e * 24 + x, 4 + y, 1, 1);
          }));
        }
      } });

    // The palette as 16 swatches; entry 0 is transparent, entries 10-15 unused.
    const picker = h("input", { type: "color", class: "dsw-pr-picker", tabindex: "-1", "aria-hidden": "true" });
    let picking = 0;
    picker.addEventListener("input", () => set(picking, picker.value));
    const swatches = [];
    const strip = h("div", { class: "dsw-pr-strip", role: "group", "aria-label": "The palette's 16 entries" });
    for (let i = 0; i < 16; i++) {
      const used = i > 0 && i < START.length;
      const b = h("button", { type: "button", class: "dsw-pr-entry" + (i === 0 ? " clear" : used ? "" : " unused"),
        disabled: !used, title: i === 0 ? "entry 0: transparent" : used ? "entry " + i + ": " + NAMES[i] : "entry " + i + ": unused",
        onclick: () => { picking = i; picker.value = hexOf(ds(shared[i])); picker.click(); } },
        h("small", { text: String(i) }));
      swatches.push(b);
      strip.append(b);
    }

    function paint() {
      swatches.forEach((b, i) => { if (shared[i]) b.style.setProperty("--swatch", css(ds(shared[i]))); });
      view.redraw();
    }

    function pixelsChanged(entries) {
      const holders = copied ? 2 : 4;
      return entries.reduce((n, i) => n + USES[i], 0) * holders;
    }
    function holdersText() { return copied ? "the left two enemies" : "all four enemies"; }

    function set(i, colour) {
      stopCycle();
      shared[i] = colour;
      paint();
      caption.textContent = "Entry " + i + " (" + NAMES[i] + ") is now " + hexOf(ds(colour)) + ". " +
        pixelsChanged([i]) + " pixels on " + holdersText() + " changed colour, from one 2-byte write. " +
        "Their pixels still hold the number " + i + ".";
    }

    function team(name) {
      stopCycle();
      const changes = TEAMS[name] || {};
      shared = START.slice();
      for (const [i, c] of Object.entries(changes)) shared[i] = c;
      paint();
      caption.textContent = name === "green" ?
        "Back to the colours the image was drawn in." :
        "Five entries rewritten, 10 bytes, and " + pixelsChanged([2, 3, 4, 8, 9]) + " pixels on " + holdersText() +
        " changed. A second team costs a second palette, not a second image.";
    }

    function flash() {
      stopCycle();
      flashing = true;
      paint();
      setTimeout(() => { flashing = false; paint(); }, 120);
      caption.textContent = "For a few frames every entry was white, then the old colours were written back: " +
        "18 bytes each way, and " + holdersText() + " flashed together.";
    }

    function startCycle() {
      if (cycling) { stopCycle(); caption.textContent = "Cycle stopped."; return; }
      cycling = setInterval(() => {
        const last = shared[CYCLE[CYCLE.length - 1]];
        for (let k = CYCLE.length - 1; k > 0; k--) shared[CYCLE[k]] = shared[CYCLE[k - 1]];
        shared[CYCLE[0]] = last;
        paint();
      }, 130);
      caption.textContent = "Entries 4, 8 and 9 pass their colours round every few frames, so the stripes seem " +
        "to flow down the belly. No pixel is redrawn; 6 bytes change per step.";
    }
    function stopCycle() { if (cycling) { clearInterval(cycling); cycling = null; } }

    host.append(
      h("p", { class: "dsw-title", text: "One palette, four enemies" }),
      view,
      h("p", { class: "dsw-small", text: "The palette. Click an entry to change its colour:" }),
      strip, picker,
      h("div", { class: "dsw-row dsw-section" },
        h("button", { type: "button", text: "Hit flash", onclick: flash }),
        h("button", { type: "button", text: "Red team", onclick: () => team("red") }),
        h("button", { type: "button", text: "Blue team", onclick: () => team("blue") }),
        h("button", { type: "button", text: "Green again", onclick: () => team("green") }),
        h("button", { type: "button", text: "Cycle the belly", onclick: startCycle })),
      h("div", { class: "dsw-row dsw-section" },
        dsw.toggle({ label: "The right two use a copy of the palette", onChange: on => {
          copied = on;
          copy = shared.slice();
          paint();
          caption.textContent = on ?
            "The right two now point at a copy, which takes a second palette slot. Change the colours and only the left two follow." :
            "All four share one palette again, and the copy's slot is free.";
        } })),
      caption);
    paint();
    caption.textContent = "Every enemy's pixels are the numbers 1 to 9. The colours are only in the palette.";
  });
})();
