// The 16 sound channels at run time (onboarding chapter 9): a song, chip sounds and effects sharing
// them. Copies Maxmod's rule for giving a new sound a channel (mmAllocChannel in
// third_party/maxmod/source/core/mas_arm.c) and duality's use of it (platform/nds/audio.cpp's
// playEffect); keep the three the same:
//   - a new sound takes the first free channel Maxmod may use (chip sounds' four are locked away
//     from it at start-up when the game has any);
//   - with none free, it takes an interruptible ("background") one: an effect started by
//     audio::play, which duality releases (mmEffectRelease). All released effects have the same
//     volume to Maxmod, so the lowest-numbered one is cut;
//   - the song's playing notes and an AudioStreamPlayer's effects are never taken; with only those
//     left, the new sound isn't played at all.
// A model: a song really takes and frees channels note by note, and a note that has faded out is
// interruptible too.
//
//     <div data-widget="sound-channels"></div>

(function () {
  "use strict";
  const CHIP = [8, 9, 14, 15];
  const KINDS = {
    song: { label: "song", swatch: "--dsw-series-1" },
    chip: { label: "chip sounds", swatch: "--dsw-series-7" },
    play: { swatch: "--dsw-series-4" },  // audio::play: may be cut
    node: { swatch: "--dsw-series-3" },  // AudioStreamPlayer: never cut
  };

  dsw.define("sound-channels", host => {
    const { h } = dsw;
    let songChannels = 8, chipSounds = true, aloud = true, audio = null;
    const chans = Array.from({ length: 16 }, () => ({ kind: null, label: "", until: 0, cutUntil: 0, voice: null }));

    // --- Sound in the page: each effect a short tone, stopped when its channel is taken. -----
    function tone(freq, secs, type, level) {
      if (!aloud) return null;
      audio = audio || new (window.AudioContext || window.webkitAudioContext)();
      const t = audio.currentTime, osc = audio.createOscillator(), gain = audio.createGain();
      osc.type = type; osc.frequency.value = freq;
      gain.gain.setValueAtTime(level, t);
      gain.gain.exponentialRampToValueAtTime(0.001, t + secs);
      osc.connect(gain).connect(audio.destination);
      osc.start(t); osc.stop(t + secs);
      return osc;
    }
    function silence(c) { if (c.voice) { try { c.voice.stop(); } catch (e) { /* already ended */ } c.voice = null; } }

    // --- Maxmod's choice of channel --------------------------------------------------------------
    const usable = i => !(chipSounds && CHIP.includes(i));
    function allocate() {
      const now = performance.now();
      for (let i = 0; i < 16; i++) if (usable(i) && (!chans[i].kind || chans[i].until < now)) return i;
      for (let i = 0; i < 16; i++) if (usable(i) && chans[i].kind === "play") return i;
      return -1;
    }

    let message = "";
    function effect(kind, label, secs, freq) {
      const i = allocate();
      if (i < 0) {
        message = "“" + label + "” wasn't played: every channel Maxmod may use holds the song or an " +
          "AudioStreamPlayer's sound, and those are never cut.";
        return false;
      }
      const c = chans[i], now = performance.now();
      if (c.kind === "play" && c.until > now) {
        message = "Channel " + i + "'s “" + c.label + "” was cut short to make room for “" + label + "”.";
        c.cutUntil = now + 700;
        silence(c);
      }
      Object.assign(c, { kind, label, until: now + secs * 1000 });
      c.voice = kind === "node" ? tone(freq, secs, "square", 0.04) : tone(freq, secs, "triangle", 0.12);
      return true;
    }

    function setSong() {
      chans.forEach(c => { if (c.kind === "song" || c.kind === "chip") { c.kind = null; } });
      chans.forEach((c, i) => { if (chipSounds && CHIP.includes(i)) { silence(c); Object.assign(c, { kind: "chip", until: Infinity }); } });
      let left = songChannels;
      for (let i = 0; i < 16 && left > 0; i++) {
        if (!usable(i)) continue;
        silence(chans[i]);
        Object.assign(chans[i], { kind: "song", until: Infinity });
        left--;
      }
      message = "";
      draw();
    }

    // --- Drawing -------------------------------------------------------------------------------
    const grid = h("div", { class: "dsw-sc-grid", role: "list", "aria-label": "The 16 sound channels" });
    const slots = chans.map((c, i) => {
      const name = h("span", { class: "dsw-sc-name" });
      const bar = h("span", { class: "dsw-sc-bar" });
      const el = h("div", { class: "dsw-sc-slot", role: "listitem" }, h("small", { text: String(i) }), name, bar);
      grid.append(el);
      return { el, name, bar };
    });
    const busy = h("p", { class: "dsw-small", "aria-live": "off" });
    const note = h("p", { class: "dsw-sm-message", "aria-live": "polite" });

    function draw() {
      const now = performance.now();
      let used = 0;
      chans.forEach((c, i) => {
        if (c.kind && c.until < now) { c.kind = null; c.voice = null; }
        const s = slots[i], k = c.kind && KINDS[c.kind];
        const cut = c.cutUntil > now;
        s.el.classList.toggle("free", !c.kind);
        s.el.classList.toggle("cut", cut);
        s.el.style.setProperty("--swatch", k ? "var(" + k.swatch + ")" : "transparent");
        s.name.textContent = cut ? "cut!" : !c.kind ? "free" : (k.label || c.label);
        const timed = c.kind === "play" || c.kind === "node";
        s.bar.style.visibility = timed ? "visible" : "hidden";
        if (timed) s.bar.style.width = Math.max(0, Math.min(1, (c.until - now) / 3000)) * 100 + "%";
        if (c.kind) used++;
      });
      busy.textContent = used + " of 16 channels busy.";
      note.textContent = message;
    }

    // --- Controls ------------------------------------------------------------------------------
    const songPick = dsw.choice({ label: "Song channels", value: songChannels,
      options: [0, 4, 8, 12].map(n => ({ value: n, label: n + " channels" })),
      onChange: v => { songChannels = Number(v); setSong(); } });
    const chipBox = dsw.toggle({ label: "The game has chip sounds", checked: true, onChange: v => { chipSounds = v; setSong(); } });
    const aloudBox = dsw.toggle({ label: "Play the effects aloud", checked: true, onChange: v => { aloud = v; } });
    const button = (text, fn) => h("button", { type: "button", text, onclick: () => { message = ""; fn(); draw(); } });
    const buttons = h("div", { class: "dsw-row" },
      button("audio::play “catch”", () => effect("play", "catch", 0.3, 880)),
      button("A burst of 10 with audio::play", () => {
        let cut = 0, lost = 0;
        for (let n = 0; n < 10; n++) {
          const before = chans.filter(c => c.cutUntil > performance.now()).length;
          if (!effect("play", "burst " + (n + 1), 0.5 + n * 0.1, 440 * Math.pow(2, n / 12))) lost++;
          if (chans.filter(c => c.cutUntil > performance.now()).length > before) cut++;
        }
        if (cut || lost) message = (cut ? cut + " sound" + (cut > 1 ? "s were" : " was") + " cut short to make room" : "") +
          (cut && lost ? ", and " : "") + (lost ? lost + " of the burst weren't played at all" : "") + ".";
      }),
      button("AudioStreamPlayer: a 3-second hum", () => effect("node", "hum", 3, 110)));

    host.append(h("p", { class: "dsw-title", text: "The 16 sound channels" }),
      h("div", { class: "dsw-row" }, songPick), h("div", { class: "dsw-row" }, chipBox, aloudBox), buttons,
      grid, busy, note,
      dsw.legend([
        { label: "the song", swatch: "var(--dsw-series-1)" }, { label: "chip sounds (locked at start-up)", swatch: "var(--dsw-series-7)" },
        { label: "audio::play (may be cut)", swatch: "var(--dsw-series-4)" }, { label: "AudioStreamPlayer (never cut)", swatch: "var(--dsw-series-3)" },
      ]));
    setSong();
    setInterval(draw, 100);
  });
})();
