// What music costs in memory (onboarding chapter 9): the same minutes of music as a tracker module,
// as a recording held in RAM in each format the channels play, or streamed from the ROM's files.
// Sizes:
//   - module: sauer2's "Dark 8bit song" (the example's music/dark.xm), 7 KB; it loops, so its size
//     doesn't grow with the minutes;
//   - in RAM: mono at 22,050 Hz, the most duality keeps for an effect
//     (asset_pipeline/sound/sound_import_settings.h); duality stores 16-bit, the hardware also plays
//     8-bit and 4-bit IMA-ADPCM;
//   - streamed: 4-bit IMA-ADPCM, stereo, 32,768 Hz in the ROM's files (32 KB a second); in RAM the
//     32 KB ring and Maxmod's 8 KB buffer (docs/learning/streaming.html, "What it costs").
// The program limit is the DS build's 3.5 MB (the linker refuses more); "the rest of the game" is an
// assumed 1 MB.
//
//     <div data-widget="music-memory"></div>

(function () {
  "use strict";
  const KB = 1024, MB = 1024 * 1024, LIMIT = 3.5 * MB, REST = 1 * MB, RATE = 22050;
  const FORMATS = [
    { value: "module", label: "Module", ram: () => 7 * KB,
      about: "A module is short samples and the notes that play them, and this song loops, so ten minutes cost what one does." },
    { value: "pcm16", label: "16-bit in RAM", ram: m => RATE * 2 * 60 * m,
      about: "A recording kept in RAM as duality keeps effects, 16 bits a sample, mono, 22,050 samples a second." },
    { value: "pcm8", label: "8-bit in RAM", ram: m => RATE * 60 * m,
      about: "Half the size, and audibly grainier. (The channels can play it; duality stores effects as 16-bit.)" },
    { value: "adpcm", label: "4-bit in RAM", ram: m => RATE / 2 * 60 * m,
      about: "IMA-ADPCM, a quarter of 16-bit's size. (The channels can play it; duality stores effects as 16-bit.)" },
    { value: "stream", label: "Streamed", ram: () => 40 * KB, rom: m => 32 * KB * 60 * m,
      about: "Streamed music stays in the ROM's files, 4 bits a sample, stereo, 32,768 samples a second, and only about a second of it is in RAM at a time." },
  ];

  const mb = b => b >= MB ? (b / MB).toFixed(b >= 10 * MB ? 0 : 1) + " MB" : dsw.size(Math.round(b));

  dsw.define("music-memory", host => {
    const { h } = dsw;
    let format = "pcm16", minutes = 1;

    const program = dsw.memoryMap({ label: "The program, which the DS loads into main RAM" });
    const rom = dsw.memoryMap({ label: "Files on the cartridge" });
    const romBox = h("div", { class: "dsw-section" }, h("span", { class: "dsw-label", text: "On the cartridge, read while it plays" }), rom);
    const about = h("p", { class: "dsw-small", "aria-live": "polite" });
    const verdict = h("p", { class: "dsw-sm-message", "aria-live": "polite" });

    function update() {
      const f = FORMATS.find(x => x.value === format), ram = f.ram(minutes), total = REST + ram;
      const over = total > LIMIT;
      program.update([
        { name: "the rest of the game", bytes: REST, swatch: "var(--dsw-neutral)" },
        { name: f.value === "stream" ? "stream buffers" : "music", bytes: ram, swatch: over ? "var(--dsw-bad)" : "var(--dsw-series-1)", note: mb(ram) },
        over ? null : { name: "free", bytes: LIMIT - total },
      ].filter(Boolean).map(b => Object.assign(b, { title: b.name + ", " + mb(b.bytes) })));
      if (f.rom) rom.update([{ name: "music", bytes: f.rom(minutes), swatch: "var(--dsw-series-2)", note: mb(f.rom(minutes)) }]);
      romBox.style.visibility = f.rom ? "visible" : "hidden";
      about.textContent = f.about;
      verdict.className = over ? "dsw-refused" : "dsw-sm-message";
      verdict.textContent = over
        ? "The program would be " + mb(total) + ", and a DS game's program can be at most 3.5 MB, so the build stops."
        : "The program is " + mb(total) + " of the 3.5 MB it may be.";
    }

    host.append(h("p", { class: "dsw-title", text: "Where the music goes" }),
      h("div", { class: "dsw-row" }, dsw.choice({ label: "Stored as", value: format,
        options: FORMATS.map(f => ({ value: f.value, label: f.label })), onChange: v => { format = v; update(); } })),
      h("div", { class: "dsw-row" }, dsw.choice({ label: "Minutes of music", value: minutes,
        options: [1, 3, 10].map(m => ({ value: m, label: m + (m > 1 ? " minutes" : " minute") })),
        onChange: v => { minutes = Number(v); update(); } })),
      h("div", { class: "dsw-section" }, h("span", { class: "dsw-label", text: "In the program (3.5 MB at most)" }), program),
      romBox, about, verdict);
    update();
  });
})();
