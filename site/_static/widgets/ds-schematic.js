// Inside the DS (onboarding chapter 1): a drawing of the parts a game meets, with their numbers.
// Nothing in it is clicked: the chapter explains the parts. Numbers: site/onboarding/numbers.md.
//
//     <div data-widget="ds-schematic"></div>

(function () {
  "use strict";

  // The parts: box (x, y, w, h in the 760 x 400 drawing), colour, title and a line under it.
  const PARTS = {
    arm9: { box: [20, 20, 300, 190], swatch: "--dsw-series-1", title: "ARM9",
      sub: "67 MHz · runs your game", main: true, },
    itcm: { box: [36, 84, 132, 46], swatch: "--dsw-series-3", title: "ITCM", sub: "32 KB · code", },
    dtcm: { box: [176, 84, 132, 46], swatch: "--dsw-series-3", title: "DTCM", sub: "16 KB · data", },
    icache: { box: [36, 140, 132, 46], swatch: "--dsw-series-4", title: "Code cache", sub: "8 KB", },
    dcache: { box: [176, 140, 132, 46], swatch: "--dsw-series-4", title: "Data cache", sub: "4 KB · 32-byte lines", },
    maths: { box: [20, 232, 140, 52], swatch: "--dsw-series-6", title: "Divider, root", sub: "36 / 26 cycles", },
    video: { box: [176, 232, 144, 52], swatch: "--dsw-series-5", title: "Video", sub: "VRAM, 2D and 3D", },
    fifo: { box: [334, 40, 92, 36], swatch: "--dsw-neutral", title: "IPC FIFO", sub: "", },
    arm7: { box: [440, 20, 300, 90], swatch: "--dsw-series-2", title: "ARM7", sub: "33 MHz · the chores", main: true, },
    sound: { box: [452, 160, 88, 48], swatch: "--dsw-series-2", title: "Sound", sub: "16 channels", },
    touch: { box: [548, 160, 88, 48], swatch: "--dsw-series-2", title: "Touch", sub: "bottom screen", },
    keys: { box: [644, 160, 88, 48], swatch: "--dsw-series-2", title: "X, Y, lid", sub: "buttons", },
    mic: { box: [452, 220, 88, 48], swatch: "--dsw-series-2", title: "Microphone", sub: "", },
    wifi: { box: [548, 220, 88, 48], swatch: "--dsw-series-2", title: "Wi-Fi", sub: "", },
    clock: { box: [644, 220, 88, 48], swatch: "--dsw-series-2", title: "Clock", sub: "date and time", },
    ram: { box: [20, 330, 720, 52], swatch: "--dsw-series-8", title: "Main RAM",
      sub: "4 MB · shared by both processors · 46 cycles when a value isn't in the cache", main: true, },
  };

  // Connections, drawn under the boxes.
  const WIRES = [
    "M90,210 V232", "M248,210 V232",              // ARM9 to the divider and video
    "M320,58 H334", "M426,58 H440",                // the FIFO between the processors
    "M320,180 H350 V330", "M440,96 H410 V330",     // each processor's bus to main RAM
    "M590,110 V130",                               // the ARM7 to its hardware
  ];

  dsw.define("ds-schematic", host => {
    const { h } = dsw;
    const svgBox = h("div", { class: "dsw-sch" });
    let s = '<svg viewBox="0 0 760 400" role="img" aria-label="The parts of the DS: the ARM9 with its fast ' +
      'memories, divider and video hardware; the ARM7 with sound, touch, X, Y, lid, microphone, Wi-Fi and ' +
      'clock; a message queue between them; and main RAM, which both reach">';
    for (const d of WIRES) s += '<path class="wire" d="' + d + '"/>';
    s += '<rect class="group" x="440" y="130" width="300" height="150" rx="6"/>' +
      '<text class="note" x="452" y="148">Only the ARM7 reaches these</text>';
    for (const p of Object.values(PARTS)) {
      const [x, y, w, hh] = p.box;
      const tx = p.main ? x + 16 : x + w / 2, anchor = p.main ? "start" : "middle";
      const ty = p.main ? y + 26 : y + (p.sub ? hh / 2 - 6 : hh / 2 + 1);
      s += '<g class="part' + (p.main ? " main" : "") + '" style="--swatch: var(' + p.swatch + ')">' +
        '<rect x="' + x + '" y="' + y + '" width="' + w + '" height="' + hh + '" rx="' + (p.main ? 8 : 5) + '"/>' +
        '<text class="title" x="' + tx + '" y="' + ty + '" text-anchor="' + anchor + '">' + p.title + '</text>' +
        (p.sub ? '<text class="sub" x="' + tx + '" y="' + (ty + (p.main ? 20 : 16)) + '" text-anchor="' + anchor + '">' + p.sub + '</text>' : "") +
        '</g>';
    }
    svgBox.innerHTML = s + "</svg>";
    host.append(h("p", { class: "dsw-title", text: "Inside the DS" }), svgBox);
  });
})();
