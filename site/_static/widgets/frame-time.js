// The frame as time (onboarding chapter 1). Four frames of one screen, one canvas column per
// scanline: 192 drawn lines, then the 71 lines of V-blank (hatched). Below, the game's work: it
// starts at a V-blank, as duality's frame loop does (app.cpp: work, then present at the next
// V-blank), and a picture presented at a V-blank is drawn from the next frame on. When the work
// runs past the next V-blank, the screen draws the old picture again.
//
// Beside the timeline, a small screen shows the line being drawn: above it the frame's picture,
// below it what the previous frame drew. The game is taken to be running already, so the first
// frame shown is in the steady state (no empty start).
//
// The reader sets the work in ARM9 cycles and the console (DS: 4260 cycles a line; DSi mode:
// 8520).
//
//     <div data-widget="frame-time"></div>

(function () {
  "use strict";
  const LINES = 263, DRAWN = 192, FRAMES = 4;
  const CYCLES_PER_LINE = { DS: 4260, DSi: 8520 }; // 6 bus cycles a pixel x 355 pixels x 2 (x 4)
  const FPS = 59.8261;

  dsw.define("frame-time", host => {
    const { h } = dsw;
    let consoleMode = "DS", work = 700000;
    let playing = !matchMedia("(prefers-reduced-motion: reduce)").matches;
    let line = 40, lastTime = null;

    const budget = () => CYCLES_PER_LINE[consoleMode] * LINES;
    const fmt = n => Math.round(n).toLocaleString("en-US");

    // The work, from well before the first frame shown, so the timeline opens mid-game. Work
    // starts at a V-blank (line 192 of a frame) and is presented at the first V-blank after it
    // ends; frame f draws the last picture presented before its line 0. Pictures are numbered so
    // that the first frame shown draws picture 1.
    function schedule() {
      const workLines = Math.max(1, work / CYCLES_PER_LINE[consoleMode]);
      const framesPerPicture = Math.ceil(workLines / LINES);
      const raw = [];
      let start = DRAWN - (2 * framesPerPicture + 2) * LINES;
      while (start < FRAMES * LINES) {
        const end = start + workLines;
        const present = DRAWN + Math.ceil((end - DRAWN) / LINES) * LINES;
        raw.push({ start, end, present });
        start = present;
      }
      const pictureAt = f => { // the picture frame f draws (index into raw, + 1)
        let p = 0;
        raw.forEach((b, i) => { if (b.present <= f * LINES) p = i + 1; });
        return p;
      };
      const offset = pictureAt(0) - 1;
      const shown = [];
      for (let f = -1; f < FRAMES; f++) shown.push(pictureAt(f) - offset); // shown[0] is frame -1
      const bars = raw.map((b, i) => Object.assign({ picture: i + 1 - offset }, b));
      return { bars, shown, framesPerPicture };
    }

    // --- The small screen -----------------------------------------------------------------------
    const SW = 128, SH = 96;
    const screen = h("canvas", { class: "dsw-ft-screen", role: "img", "aria-label": "The screen, drawn line by line" });
    const sctx = screen.getContext("2d");

    // --- The timeline -------------------------------------------------------------------------------
    const canvas = h("canvas", { class: "dsw-ft-timeline", role: "img",
      "aria-label": "Four frames as time: the screen's lines and the game's work" });
    const ctx = canvas.getContext("2d");
    const LEFT = 64, TOP = 24, ROW = 30, GAP = 16, BOTTOM = 6;
    const HEIGHT = TOP + ROW + GAP + ROW + BOTTOM;

    const nowText = h("p", { class: "dsw-small dsw-ft-now", "aria-live": "off" });
    const result = h("p", { class: "dsw-ft-result", "aria-live": "polite" });

    const c = name => dsw.colour(host, name);
    const pictureColour = p => c(p % 2 ? "--dsw-series-1" : "--dsw-series-7");

    function sized(cv, cx, width, height) {
      const ratio = window.devicePixelRatio || 1;
      cv.width = Math.round(width * ratio); cv.height = Math.round(height * ratio);
      cv.style.width = width + "px"; cv.style.height = height + "px";
      cx.setTransform(ratio, 0, 0, ratio, 0, 0);
      cx.clearRect(0, 0, width, height);
      cx.font = "12px " + getComputedStyle(host).fontFamily;
      cx.textBaseline = "middle";
    }

    function hatch(cx, x, y, w, hgt, colour) {
      cx.save();
      cx.beginPath(); cx.rect(x, y, w, hgt); cx.clip();
      cx.strokeStyle = colour; cx.lineWidth = 1;
      for (let i = -hgt; i < w; i += 6) { cx.beginPath(); cx.moveTo(x + i, y + hgt); cx.lineTo(x + i + hgt, y); cx.stroke(); }
      cx.restore();
    }

    function drawScreen(s) {
      sized(screen, sctx, SW, SH);
      const f = Math.floor(line / LINES), l = Math.floor(line) % LINES;
      const now = s.shown[f + 1], before = s.shown[f];
      const beam = Math.min(l, DRAWN) * SH / DRAWN;
      sctx.fillStyle = pictureColour(now);
      sctx.fillRect(0, 0, SW, beam);
      sctx.fillStyle = pictureColour(before);
      sctx.fillRect(0, beam, SW, SH - beam);
      sctx.fillStyle = "#fff";
      sctx.textAlign = "center";
      sctx.font = "600 13px " + getComputedStyle(host).fontFamily;
      if (beam > SH / 2 + 8 || l >= DRAWN) sctx.fillText("picture " + now, SW / 2, SH / 2);
      else if (beam < SH / 2 - 8) sctx.fillText("picture " + before, SW / 2, SH / 2);
      if (l < DRAWN) { sctx.fillStyle = "#fff"; sctx.fillRect(0, beam - 1, SW, 2); }
      else { sctx.fillStyle = "rgba(0,0,0,0.35)"; sctx.fillRect(0, 0, SW, SH); sctx.fillStyle = "#fff"; sctx.fillText("V-blank", SW / 2, SH - 14); }
      nowText.textContent = l < DRAWN
        ? "Frame " + (f + 1) + ", drawing line " + l
        : "Frame " + (f + 1) + ", line " + l + ", in the V-blank";
    }

    function drawTimeline(s) {
      const width = Math.max(300, (canvas.parentElement ? canvas.parentElement.clientWidth : 600));
      sized(canvas, ctx, width, HEIGHT);
      const ink = c("--dsw-ink"), muted = c("--dsw-muted"), lineColour = c("--dsw-line");
      const workColour = c("--dsw-series-2"), bad = c("--dsw-bad");
      const span = width - LEFT - 2, x = l => LEFT + l / (FRAMES * LINES) * span;
      const gameY = TOP + ROW + GAP;

      ctx.fillStyle = muted;
      ctx.textAlign = "left";
      ctx.fillText("Screen", 0, TOP + ROW / 2);
      ctx.fillText("Game", 0, gameY + ROW / 2);

      for (let f = 0; f < FRAMES; f++) {
        const x0 = x(f * LINES), x1 = x(f * LINES + DRAWN), x2 = x((f + 1) * LINES);
        const picture = s.shown[f + 1], repeated = picture === s.shown[f];
        // Frame label and a light rule down both rows at the frame's start.
        ctx.fillStyle = muted;
        ctx.textAlign = "center";
        ctx.fillText("frame " + (f + 1), (x0 + x2) / 2, 9);
        ctx.fillStyle = lineColour;
        ctx.fillRect(Math.round(x0), TOP - 4, 1, gameY + ROW - TOP + 4);
        // Drawn lines: the picture's colour, red when it is the last frame's again.
        ctx.fillStyle = repeated ? bad : pictureColour(picture);
        ctx.globalAlpha = repeated ? 0.4 : 0.9;
        ctx.fillRect(x0 + 1, TOP, x1 - x0 - 1, ROW);
        ctx.globalAlpha = 1;
        // V-blank: hatched.
        hatch(ctx, x1, TOP, x2 - x1 - 1, ROW, lineColour);
        // The picture's name, as long as fits.
        ctx.fillStyle = repeated ? ink : "#fff";
        const room = x1 - x0 - 8;
        const names = repeated ? ["picture " + picture + " again", picture + " again", "again"]
                               : ["picture " + picture, String(picture)];
        const name = names.find(n => ctx.measureText(n).width <= room);
        if (name) ctx.fillText(name, (x0 + x1) / 2, TOP + ROW / 2);
      }
      ctx.fillStyle = lineColour;
      ctx.fillRect(Math.round(x(FRAMES * LINES)) - 1, TOP - 4, 1, gameY + ROW - TOP + 4);

      // The game's work: a bar per picture, cut to the timeline.
      ctx.save();
      ctx.beginPath(); ctx.rect(LEFT, gameY, span, ROW); ctx.clip();
      for (const b of s.bars) {
        if (b.end < 0 || b.start > FRAMES * LINES) continue;
        const x0 = x(b.start) + 1, x1 = x(b.end);
        ctx.fillStyle = workColour;
        ctx.fillRect(x0, gameY + 4, Math.max(2, x1 - x0), ROW - 8);
        if (b.end > b.start + LINES) { // ran past the next V-blank: mark where it should have ended
          ctx.fillStyle = bad;
          ctx.fillRect(x(b.start + LINES) - 1, gameY, 2, ROW);
        }
        const visible = Math.min(x1, LEFT + span) - Math.max(x0, LEFT);
        if (visible > 24 && b.picture >= 1) {
          ctx.fillStyle = "#fff";
          ctx.textAlign = "center";
          ctx.fillText(String(b.picture), (Math.max(x0, LEFT) + Math.min(x1, LEFT + span)) / 2, gameY + ROW / 2);
        }
      }
      ctx.restore();

      // The line being drawn now, across the screen row.
      const lx = x(line);
      ctx.fillStyle = ink;
      ctx.fillRect(lx - 1, TOP - 3, 2, ROW + 6);
    }

    function draw() {
      const s = schedule();
      drawScreen(s);
      drawTimeline(s);
    }

    function update() {
      meter.set(work, budget());
      const { framesPerPicture } = schedule();
      const speed = ["", "", "half", "a third of its", "a quarter of its"][framesPerPicture] || "1/" + framesPerPicture + " of its";
      result.textContent = framesPerPicture === 1
        ? "The work fits in one frame, so the screen gets a new picture " + FPS.toFixed(2) + " times a second."
        : "The work takes " + framesPerPicture + " frames, so every picture stays on the screen for " +
          framesPerPicture + " frames. The game now runs at " + speed + " speed, with " +
          (FPS / framesPerPicture).toFixed(2) + " new pictures a second.";
      result.classList.toggle("over", framesPerPicture > 1);
      draw();
    }

    // The moving line: one frame every 1.5 seconds, 90 times slower than the DS.
    function tick(time) {
      if (playing) {
        if (lastTime !== null) line = (line + (time - lastTime) / 1500 * LINES) % (FRAMES * LINES);
        lastTime = time;
        draw();
      } else lastTime = null;
      requestAnimationFrame(tick);
    }

    const meter = dsw.counter({ label: "The game's work in one frame (ARM9 cycles)", limit: budget(), format: fmt });
    const slider = dsw.slider({ label: "Work", min: 0, max: 3000000, step: 10000, value: work,
      format: v => fmt(v) + " cycles", onInput: v => { work = v; update(); } });
    const mode = dsw.choice({ label: "Console", value: consoleMode, options: [
      { value: "DS", label: "DS (67 MHz)" }, { value: "DSi", label: "DSi mode (134 MHz)" }],
      onChange: v => { consoleMode = v; update(); } });
    // Pause / play the drawing (90 times slower than the DS: one frame every 1.5 seconds).
    const play = h("button", { type: "button", class: "dsw-ft-play" });
    const showPlay = () => {
      play.textContent = playing ? "⏸ Pause" : "▶ Play";
      play.setAttribute("aria-label", playing ? "Pause the drawing" : "Play the drawing");
    };
    play.addEventListener("click", () => { playing = !playing; showPlay(); });
    showPlay();
    const legend = dsw.legend([
      { label: "Drawing a picture", swatch: "var(--dsw-series-1)" },
      { label: "Drawing the last picture again", swatch: "var(--dsw-bad)" },
      { label: "V-blank", swatch: null },
      { label: "The game's work", swatch: "var(--dsw-series-2)" }]);

    host.append(
      h("p", { class: "dsw-title", text: "Drawing the screen while the game works" }),
      h("div", { class: "dsw-ft-controls" }, slider, mode),
      meter,
      h("div", { class: "dsw-ft-body" },
        h("div", { class: "dsw-ft-screenbox" }, screen, nowText, play),
        h("div", { class: "dsw-ft-timebox" }, canvas, legend)),
      result);
    new ResizeObserver(draw).observe(host);
    dsw.onTheme(draw);
    update();
    requestAnimationFrame(tick);
  });
})();
