// Two engines, two screens (onboarding chapter 2): the main and sub 2D engines side by side, each
// with its four background layers and its sprites, wired to the screen it drives. "Swap the
// screens" flips the one bit that decides which engine drives which screen: the wires cross and
// each engine's picture moves with it, unchanged. "The ship on both screens" puts the same sprite
// on the sub engine's screen too, which means a second copy of its image in the sub engine's
// memory. Numbers: site/onboarding/numbers.md.
//
//     <div data-widget="two-engines"></div>

(function () {
  "use strict";

  // Each engine's layers and what it can be given (the most VRAM a recipe can hand it).
  const ENGINES = {
    main: {
      title: "Main engine", swatch: "--dsw-series-1",
      layers: ["3D picture", "off", "sky (image)", "off"],
      limits: "backgrounds up to 512 KB · sprites up to 256 KB",
      only: "only here: 3D, display capture",
    },
    sub: {
      title: "Sub engine", swatch: "--dsw-series-2",
      layers: ["off", "text", "map (tiles)", "off"],
      limits: "backgrounds up to 128 KB · sprites up to 128 KB",
      only: "",
    },
  };
  const SHIP_BYTES = 512; // a 32x32 sprite at 16 colours

  // The pictures, drawn in a 256 x 192 screen's own pixels.
  function mainPicture(ship) {
    return '<rect width="256" height="192" fill="#79b8f0"/>' +                      // BG2: the sky
      '<rect y="140" width="256" height="52" fill="#5b9b4c"/>' +
      '<circle cx="214" cy="38" r="16" fill="#ffe27a"/>' +
      '<polygon points="128,58 166,76 128,94 90,76" fill="#f4b04a"/>' +              // BG0: the 3D cube
      '<polygon points="90,76 128,94 128,136 90,118" fill="#c4612b"/>' +
      '<polygon points="166,76 128,94 128,136 166,118" fill="#e08b3c"/>' +
      (ship ? shipShape(40, 104) : "");
  }
  function subPicture(ship) {
    let s = '<rect width="256" height="192" fill="#1c2233"/>';
    for (let y = 0; y < 6; y++)                                                       // BG2: map tiles
      for (let x = 0; x < 8; x++)
        s += '<rect x="' + (x * 32 + 1) + '" y="' + (y * 24 + 40) + '" width="30" height="22" fill="' +
          ((x * 7 + y * 3) % 5 === 0 ? "#3e6b4a" : (x + y) % 2 ? "#2b3550" : "#323e5c") + '"/>';
    s += '<rect x="16" y="12" width="74" height="10" rx="2" fill="#e8ecf4"/>' +        // BG1: text
      '<rect x="100" y="12" width="46" height="10" rx="2" fill="#e8ecf4"/>';
    return s + (ship ? shipShape(150, 110) : "");
  }
  function shipShape(x, y) { // the sprite: 32 x 32
    return '<g transform="translate(' + x + ',' + y + ')">' +
      '<polygon points="16,0 30,28 16,22 2,28" fill="#fafafa" stroke="#30333a" stroke-width="2"/></g>';
  }

  dsw.define("two-engines", host => {
    const { h } = dsw;
    let swapped = false, shipOnBoth = false;
    const svgBox = h("div", { class: "dsw-sch dsw-te" });
    const caption = h("p", { class: "dsw-te-caption", "aria-live": "polite" });
    const esc = s => s.replace(/&/g, "&amp;").replace(/</g, "&lt;");

    // One engine's box at (x, y): title, its four layers, its sprites, what it can have.
    function engineBox(id, x, y, ship) {
      const e = ENGINES[id];
      let s = '<g class="part main" style="--swatch: var(' + e.swatch + ')">' +
        '<rect x="' + x + '" y="' + y + '" width="330" height="176" rx="8"/>' +
        '<text class="title" x="' + (x + 16) + '" y="' + (y + 26) + '">' + e.title + '</text>' +
        '<text class="sub" x="' + (x + 314) + '" y="' + (y + 26) + '" text-anchor="end">' + esc(e.only) + '</text>';
      e.layers.forEach((what, i) => {
        const ly = y + 40 + i * 22, off = what === "off";
        s += '<rect class="te-layer' + (off ? " off" : "") + '" x="' + (x + 16) + '" y="' + ly + '" width="146" height="18" rx="3"/>' +
          '<text class="te-small" x="' + (x + 24) + '" y="' + (ly + 13) + '">BG' + i + ' · ' + what + '</text>';
      });
      s += '<rect class="te-layer' + (ship ? "" : " off") + '" x="' + (x + 172) + '" y="' + (y + 40) + '" width="142" height="84" rx="3"/>' +
        '<text class="te-small" x="' + (x + 180) + '" y="' + (y + 56) + '">Sprites: ' + (ship ? 1 : 0) + ' of 128</text>' +
        '<text class="te-small" x="' + (x + 180) + '" y="' + (y + 76) + '">' + (ship ? "ship image: " + dsw.size(SHIP_BYTES) : "no images") + '</text>' +
        '<text class="te-small" x="' + (x + 180) + '" y="' + (y + 96) + '">own palettes, own VRAM</text>' +
        '<text class="sub" x="' + (x + 16) + '" y="' + (y + 152) + '">' + esc(e.limits) + '</text>';
      return s + "</g>";
    }

    // A screen at (x, y), 192 x 144 (three quarters of the real size), with an engine's picture.
    function screen(label, x, y, picture, touch) {
      return '<text class="note" x="' + x + '" y="' + (y - 6) + '">' + label + (touch ? " · touch" : "") + '</text>' +
        '<g transform="translate(' + x + ',' + y + ') scale(0.75)">' + picture + '</g>' +
        '<rect class="te-frame' + (touch ? " touch" : "") + '" x="' + x + '" y="' + y + '" width="192" height="144" rx="2"/>';
    }

    function render() {
      const mainY = 16, subY = 216, topY = 26, bottomY = 230;
      const mainScreenY = swapped ? bottomY : topY, subScreenY = swapped ? topY : bottomY;
      let s = '<svg viewBox="0 0 760 410" role="img" aria-label="' +
        "The main engine drives the " + (swapped ? "bottom" : "top") + " screen and the sub engine the " +
        (swapped ? "top" : "bottom") + ' screen">';
      // Wires: from each engine's right edge to the middle of its screen.
      s += '<path class="te-wire" style="--swatch: var(--dsw-series-1)" d="M350,' + (mainY + 88) +
        ' C450,' + (mainY + 88) + ' 450,' + (mainScreenY + 72) + ' 548,' + (mainScreenY + 72) + '"/>';
      s += '<path class="te-wire" style="--swatch: var(--dsw-series-2)" d="M350,' + (subY + 88) +
        ' C450,' + (subY + 88) + ' 450,' + (subScreenY + 72) + ' 548,' + (subScreenY + 72) + '"/>';
      s += engineBox("main", 20, mainY, true) + engineBox("sub", 20, subY, shipOnBoth);
      s += screen("Top screen", 548, topY, swapped ? subPicture(shipOnBoth) : mainPicture(true), false);
      s += screen("Bottom screen", 548, bottomY, swapped ? mainPicture(true) : subPicture(shipOnBoth), true);
      svgBox.innerHTML = s + "</svg>";

      caption.textContent = (swapped
        ? "Swapped: the main engine now drives the bottom screen, so the 3D is down there. One bit changed; nothing in video memory moved."
        : "The main engine drives the top screen, the sub engine the bottom one.") +
        (shipOnBoth
          ? " The ship is on both screens, so its image is in each engine's memory: " + dsw.size(SHIP_BYTES) + " twice."
          : "");
    }

    const controls = h("div", { class: "dsw-row" },
      dsw.toggle({ label: "Swap the screens", onChange: v => { swapped = v; render(); } }),
      dsw.toggle({ label: "The ship on both screens", onChange: v => { shipOnBoth = v; render(); } }));
    host.append(h("p", { class: "dsw-title", text: "Two engines, two screens" }), controls, svgBox, caption);
    render();
  });
})();
