// Inside the DS (onboarding chapter 1): a schematic of the parts a game meets, as an SVG the
// reader clicks. Each part says what it is, its numbers, and which chapter covers it. A toggle
// switches the numbers between a DS and a DSi in DSi mode. Numbers: site/onboarding/numbers.md.
//
//     <div data-widget="ds-schematic"></div>

(function () {
  "use strict";

  // The parts: box (x, y, w, h in the 760 x 400 drawing), colour, title, a line under it, and
  // the text shown when clicked. Strings may depend on the console: functions of dsi.
  const PARTS = {
    arm9: { box: [20, 20, 300, 190], swatch: "--dsw-series-1", title: "ARM9",
      sub: dsi => (dsi ? "134" : "67") + " MHz · runs your game", main: true,
      text: dsi => "The processor your game runs on. Your scripts, the nodes, physics and getting the next picture ready all happen here. " +
        "At " + (dsi ? "134" : "67") + " MHz it has " + (dsi ? "2,240,760" : "1,120,380") + " cycles for each frame." },
    itcm: { box: [36, 84, 132, 46], swatch: "--dsw-series-3", title: "ITCM", sub: () => "32 KB · code",
      text: () => "Instruction memory right beside the processor. Code here never waits for memory. duality puts the few functions that run for every line of the screen here." },
    dtcm: { box: [176, 84, 132, 46], swatch: "--dsw-series-3", title: "DTCM", sub: () => "16 KB · data",
      text: () => "Data memory right beside the processor, where every read takes one cycle. duality keeps the stack here." },
    icache: { box: [36, 140, 132, 46], swatch: "--dsw-series-4", title: "Code cache", sub: () => "8 KB",
      text: () => "Copies of the code that ran most recently from main RAM, so a loop doesn't fetch its own instructions from main RAM every time round." },
    dcache: { box: [176, 140, 132, 46], swatch: "--dsw-series-4", title: "Data cache", sub: () => "4 KB · 32-byte lines",
      text: () => "Copies of the data read most recently from main RAM, in lines of 32 bytes. A read that finds its value here takes one cycle; one that doesn't (a cache miss) takes 46 and loads the whole line." },
    maths: { box: [20, 232, 140, 52], swatch: "--dsw-series-6", title: "Divider, root", sub: () => "36 / 26 cycles",
      text: () => "The ARM9 has no divide instruction, so the DS adds a divider (36 cycles for a 32-bit division, 68 for 64-bit) and a square-root unit (26 cycles). duality's maths uses both." },
    video: { box: [176, 232, 144, 52], swatch: "--dsw-series-5", title: "Video", sub: () => "VRAM, 2D and 3D",
      text: () => "656 KB of video memory, two 2D engines and a 3D engine, which together draw the two screens. Chapters 2 to 8 are about this box." },
    fifo: { box: [334, 40, 92, 36], swatch: "--dsw-neutral", title: "IPC FIFO", sub: () => "",
      text: () => "A queue of short messages between the two processors. When your game plays a sound, the ARM9 puts a message here and the ARM7 does the rest." },
    arm7: { box: [440, 20, 300, 90], swatch: "--dsw-series-2", title: "ARM7", sub: () => "33 MHz · the chores", main: true,
      text: () => "The second processor. It runs a ready-made program (from BlocksDS) that plays sound and reads the hardware only it is wired to. You never write code for it." },
    sound: { box: [452, 160, 88, 48], swatch: "--dsw-series-2", title: "Sound", sub: () => "16 channels",
      text: () => "16 hardware sound channels, played by the ARM7. Chapter 9." },
    touch: { box: [548, 160, 88, 48], swatch: "--dsw-series-2", title: "Touch", sub: () => "bottom screen",
      text: () => "The touch screen is the bottom one only. The ARM7 reads it and passes the position on. Chapter 11." },
    keys: { box: [644, 160, 88, 48], swatch: "--dsw-series-2", title: "X, Y, lid", sub: () => "buttons",
      text: () => "The X and Y buttons and the lid are wired to the ARM7; the other buttons the ARM9 reads itself. duality hides the difference, so your game never has to care which is which." },
    mic: { box: [452, 220, 88, 48], swatch: "--dsw-series-2", title: "Microphone", sub: () => "",
      text: () => "Read by the ARM7. duality gives your game its level, as a kind of input." },
    wifi: { box: [548, 220, 88, 48], swatch: "--dsw-series-2", title: "Wi-Fi", sub: () => "",
      text: () => "Wireless, reached only through the ARM7." },
    clock: { box: [644, 220, 88, 48], swatch: "--dsw-series-2", title: "Clock", sub: () => "date and time",
      text: () => "The real-time clock, and the owner's settings (name, birthday, language), read through the ARM7." },
    ram: { box: [20, 330, 720, 52], swatch: "--dsw-series-8", title: "Main RAM",
      sub: dsi => (dsi ? "16" : "4") + " MB · shared by both processors · 46 cycles when a value isn't in the cache", main: true,
      text: dsi => "The big memory, " + (dsi ? "16" : "4") +
        " MB of it. Your code, your nodes and all the game's data live here. It's outside the processors and slow to reach, which is why the caches and TCM exist." },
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
    let dsi = false, selected = "arm9";
    const svgBox = h("div", { class: "dsw-sch" });
    const info = h("div", { class: "dsw-card dsw-sch-info", "aria-live": "polite" });
    const esc = s => s.replace(/&/g, "&amp;").replace(/</g, "&lt;");

    function render() {
      let s = '<svg viewBox="0 0 760 400" role="group" aria-label="The parts of the DS">';
      for (const d of WIRES) s += '<path class="wire" d="' + d + '"/>';
      s += '<rect class="group" x="440" y="130" width="300" height="150" rx="6"/>' +
        '<text class="note" x="452" y="148">Only the ARM7 reaches these</text>';
      for (const [id, p] of Object.entries(PARTS)) {
        const [x, y, w, hh] = p.box, sub = p.sub(dsi);
        const tx = p.main ? x + 16 : x + w / 2, anchor = p.main ? "start" : "middle";
        const ty = p.main ? y + 26 : y + (sub ? hh / 2 - 6 : hh / 2 + 1);
        s += '<g class="part' + (id === selected ? " selected" : "") + (p.main ? " main" : "") +
          '" data-part="' + id + '" tabindex="0" role="button" aria-pressed="' + (id === selected) +
          '" style="--swatch: var(' + p.swatch + ')">' +
          '<rect x="' + x + '" y="' + y + '" width="' + w + '" height="' + hh + '" rx="' + (p.main ? 8 : 5) + '"/>' +
          '<text class="title" x="' + tx + '" y="' + ty + '" text-anchor="' + anchor + '">' + esc(p.title) + '</text>' +
          (sub ? '<text class="sub" x="' + tx + '" y="' + (ty + (p.main ? 20 : 16)) + '" text-anchor="' + anchor + '">' + esc(sub) + '</text>' : "") +
          '</g>';
      }
      s += "</svg>";
      svgBox.innerHTML = s;
      const p = PARTS[selected];
      info.textContent = "";
      info.append(h("h4", { text: p.title }), h("p", { text: p.text(dsi) }));
    }

    function choose(target) {
      const part = target.closest && target.closest("[data-part]");
      if (!part) return;
      selected = part.dataset.part;
      render();
      const again = svgBox.querySelector('[data-part="' + selected + '"]');
      if (again) again.focus({ preventScroll: true });
    }
    svgBox.addEventListener("click", e => choose(e.target));
    svgBox.addEventListener("keydown", e => {
      if (e.key === "Enter" || e.key === " ") { e.preventDefault(); choose(e.target); }
    });

    const mode = dsw.choice({ label: "Console", value: "DS", options: [
      { value: "DS", label: "DS" }, { value: "DSi", label: "DSi in DSi mode" }],
      onChange: v => { dsi = v === "DSi"; render(); } });

    host.append(h("p", { class: "dsw-title", text: "Inside the DS" }), mode, svgBox, info);
    render();
  });
})();
