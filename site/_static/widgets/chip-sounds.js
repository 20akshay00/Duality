// Chip sounds (onboarding chapter 9): a sound made by a square-wave or noise channel from a few
// numbers, stepped once a frame. Copies the engine's stepping (audio/chip_voice.cpp: the envelope,
// slide, vibrato, arpeggio, repeat; rates CHIP_MIN_RATE..CHIP_MAX_RATE) and the channel itself
// (platform/pc/ds_sound/psg_channel.h: 8 steps a period for a square, the 15-bit noise register),
// and the editor's random presets; keep them the same. Plays through Web Audio at 32,768 Hz.
//
//     <div data-widget="chip-sounds"></div>

(function () {
  "use strict";
  const NOTE0_HZ = 8.17579891564371, MIN_RATE = 256, MAX_RATE = 65535, OUT_RATE = 32768;

  const KINDS = {
    "Pickup":    r => ({ frequency: r(700, 1800), duty: 4, sustain: r(.02, .08), punch: r(.3, .6), decay: r(.1, .3), arpeggio: 12, arpeggioTime: r(.04, .09) }),
    "Laser":     r => ({ frequency: r(600, 2400), duty: 2, slide: -r(40, 140), dutySweep: r(-8, 8), sustain: r(.04, .12), decay: r(.05, .2) }),
    "Explosion": r => ({ wave: "noise", frequency: r(40, 500), slide: -r(0, 20), sustain: r(.08, .3), punch: r(.2, .8), decay: r(.3, .9) }),
    "Power-up":  r => ({ frequency: r(200, 700), duty: 4, slide: r(10, 50), repeat: r(.06, .2), sustain: r(.2, .45), decay: r(.1, .4) }),
    "Hit":       r => ({ wave: "noise", frequency: r(200, 1500), slide: -r(20, 90), sustain: r(.02, .08), punch: r(0, .5), decay: r(.05, .2) }),
    "Jump":      r => ({ frequency: r(200, 500), duty: 3, slide: r(20, 70), sustain: r(.05, .15), decay: r(.05, .2) }),
    "Blip":      r => ({ frequency: r(400, 1600), duty: 2, sustain: r(.02, .07), decay: r(.01, .06) }),
  };

  // One entry per frame: the channel's rate (steps a second), volume 0-127, duty 0-6, and the
  // pitch in semitones for the plot.
  function frames(p) {
    const s = Object.assign({ wave: "square", volume: .5, frequency: 440, slide: 0, slideChange: 0, vibratoDepth: 0,
      vibratoSpeed: 0, arpeggio: 0, arpeggioTime: 0, repeat: 0, duty: 4, dutySweep: 0, attack: 0, sustain: .1,
      punch: 0, decay: .2 }, p);
    const A = Math.round(s.attack * 60), S = Math.round(s.sustain * 60), D = Math.round(s.decay * 60);
    const L = Math.max(1, A + S + D);
    const arpF = s.arpeggio && s.arpeggioTime ? Math.max(1, Math.round(s.arpeggioTime * 60)) : 0;
    const rep = Math.round(s.repeat * 60);
    const start = 12 * Math.log2(s.frequency / NOTE0_HZ);
    let note = start, slide = s.slide / 60, duty = s.duty, since = 0, phase = 0;
    const out = [];
    for (let t = 0; t < L; t++) {
      const env = t < A ? t / A : t < A + S ? 1 + s.punch * (A + S - t) / S : D ? (L - t) / D : 1;
      const vol = Math.min(127, Math.round(s.volume * env * 127));
      const n = note + s.vibratoDepth * Math.sin(phase);
      const rate = Math.min(MAX_RATE, Math.round(8 * NOTE0_HZ * Math.pow(2, n / 12)));
      if (rate < MIN_RATE) break; // slid below the lowest tone: the end
      out.push({ rate, vol, duty: Math.min(7, Math.max(1, Math.round(duty))) - 1, note: n });
      since++; slide += s.slideChange / 3600; note += slide; phase += 2 * Math.PI * s.vibratoSpeed / 60;
      duty = Math.min(7, Math.max(1, duty + s.dutySweep / 60));
      if (arpF && since === arpF) note += s.arpeggio;
      if (rep && since >= rep) { since = 0; note = start; slide = s.slide / 60; duty = s.duty; }
    }
    return { s, frames: out };
  }

  // The channel: a square is high for duty + 1 of every 8 steps; noise is a 15-bit shift register.
  function render(c) {
    const samples = new Float32Array(Math.ceil(c.frames.length * OUT_RATE / 60));
    let frac = 0, step = 0, lfsr = 0x7FFF, high = false, at = 0;
    c.frames.forEach((f, i) => {
      const end = Math.floor((i + 1) * OUT_RATE / 60);
      for (; at < end; at++) {
        const on = c.s.wave === "noise" ? high : step <= f.duty;
        samples[at] = (on ? 1 : -1) * f.vol / 127 * 0.5;
        for (frac += f.rate; frac >= OUT_RATE; frac -= OUT_RATE) {
          if (c.s.wave === "noise") { const o = lfsr & 1; lfsr >>= 1; if (o) lfsr ^= 0x6000; high = !o; }
          else step = (step + 1) & 7;
        }
      }
    });
    return samples;
  }

  dsw.define("chip-sounds", host => {
    const { h } = dsw;
    let audio = null, last = null;
    const canvas = h("canvas", { class: "dsw-cs-plot", role: "img", "aria-label": "Each frame's pitch and volume" });
    const caption = h("p", { class: "dsw-small", "aria-live": "polite", text: "Press a button to make a sound." });
    const file = h("pre", { "aria-live": "off" });

    function plot() {
      const c = last, ratio = window.devicePixelRatio || 1;
      canvas.width = Math.max(1, canvas.clientWidth * ratio); canvas.height = 120 * ratio;
      const g = canvas.getContext("2d"), W = canvas.width, H = canvas.height;
      g.clearRect(0, 0, W, H);
      if (!c || !c.frames.length) return;
      const n = c.frames.length, bw = W / n;
      const notes = c.frames.map(f => f.note), lo = Math.min(...notes) - 1, hi = Math.max(...notes) + 1;
      g.fillStyle = dsw.colour(host, "--dsw-series-1");
      c.frames.forEach((f, i) => g.fillRect(i * bw, H - f.vol / 127 * H, Math.max(1, bw - 1), f.vol / 127 * H));
      g.strokeStyle = dsw.colour(host, "--dsw-series-4"); g.lineWidth = 2 * ratio; g.beginPath();
      c.frames.forEach((f, i) => { // a step per frame, as the channel hears it
        const y = H - (f.note - lo) / (hi - lo) * H;
        if (i) g.lineTo(i * bw, y); else g.moveTo(0, y);
        g.lineTo((i + 1) * bw, y);
      });
      g.stroke();
    }

    function make(kind) {
      const r = (a, z) => Math.round((a + Math.random() * (z - a)) * 1000) / 1000;
      const params = KINDS[kind](r);
      last = frames(params);
      audio = audio || new (window.AudioContext || window.webkitAudioContext)();
      const data = render(last), buffer = audio.createBuffer(1, Math.max(1, data.length), OUT_RATE);
      buffer.copyToChannel(data, 0);
      const src = audio.createBufferSource();
      src.buffer = buffer; src.connect(audio.destination); src.start();
      const secs = last.frames.length / 60;
      caption.textContent = kind + ": " + last.frames.length + " frames (" + secs.toFixed(2) + " s) on a " +
        (last.s.wave === "noise" ? "noise channel" : "square-wave channel") + ", changed once a frame. " +
        "No sample data, only the numbers below.";
      file.textContent = JSON.stringify(Object.assign({ wave: "square" }, params), null, 1).replace(/\n\s*/g, " ");
      plot();
    }

    const buttons = h("div", { class: "dsw-row" },
      Object.keys(KINDS).map(k => h("button", { type: "button", text: k, onclick: () => make(k) })));
    host.append(h("p", { class: "dsw-title", text: "Chip sounds" }), buttons, canvas,
      dsw.legend([{ label: "pitch, one step a frame", swatch: "var(--dsw-series-4)" },
                  { label: "volume", swatch: "var(--dsw-series-1)" }]),
      caption, file);
    dsw.onTheme(plot);
    new ResizeObserver(plot).observe(canvas);
  });
})();
