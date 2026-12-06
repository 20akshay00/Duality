// 3D on both screens (onboarding chapter 8): the DS's one 3D engine draws one picture a frame, on
// the main engine's screen. To give both screens 3D, a game swaps which screen the main engine
// drives every frame and captures each picture into a VRAM bank; the other screen shows the last
// capture. Each screen then gets a new picture every second frame. Two turning shapes, stepped a
// frame at a time or played (slowed down if wanted), show where each screen's picture comes from
// and how the motion goes in double steps.
//
// The scheme is docs/learning/3d.html section 6's (display capture: GBATEK "DS Video Capture and Main
// Memory Display Mode"); duality doesn't do it yet (docs/3d-plan.md, 3D-15).
//
//     <div data-widget="capture-frames"></div>

(function () {
  "use strict";

  const W = 256, H = 192, GAP = 10;

  // A turning shape, as a polygon outline seen from the front: n points at `angle`.
  function shape(ctx, cx, cy, r, n, angle, fill) {
    ctx.fillStyle = fill;
    ctx.beginPath();
    for (let i = 0; i < n; i++) {
      const a = angle + 2 * Math.PI * i / n;
      const rr = i % 2 ? r * 0.45 : r;
      ctx.lineTo(cx + Math.cos(a) * rr, cy + Math.sin(a) * rr);
    }
    ctx.closePath(); ctx.fill();
  }

  dsw.define("capture-frames", host => {
    const { h } = dsw;
    let both = true, playing = false, slow = true, frame = 1, last = 0; // from 1: frame 0 has no capture before it
    const caption = h("p", { "aria-live": "polite" });
    const spin = f => f * 0.09; // a fast turn, so the steps show

    const canvas = dsw.pixelCanvas({ width: W, height: 2 * H + GAP, maxScale: 2, label: "The two screens, frame by frame",
      draw(ctx) {
        const mainOnTop = !both || frame % 2 === 0;
        const ink = dsw.colour(host, "--dsw-panel") || "#eee";
        ctx.fillStyle = ink; ctx.fillRect(0, H, W, GAP);
        // Which frame's picture each screen shows.
        const topFrame = both ? (frame % 2 === 0 ? frame : frame - 1) : frame;
        const bottomFrame = both ? (frame % 2 === 1 ? frame : frame - 1) : -1;
        for (const [y, shown, colour, live] of [[0, topFrame, "#ee7fac", mainOnTop], [H + GAP, bottomFrame, "#7fb8ee", !mainOnTop]]) {
          ctx.fillStyle = "#151a2a"; ctx.fillRect(0, y, W, H);
          ctx.font = "11px sans-serif"; ctx.textBaseline = "top"; ctx.fillStyle = "#e8ecf4";
          if (shown < 0) {
            ctx.fillText("The sub engine: 2D only, no 3D", 8, y + 8);
            continue;
          }
          shape(ctx, W / 2, y + H / 2 + 6, 60, 10, spin(shown), colour);
          ctx.fillText(live ? `Main engine, drawn this frame (${frame})` : `Capture of frame ${shown}, shown again`, 8, y + 8);
        }
        caption.textContent = both
          ? `Frame ${frame}: the main engine drives the ${mainOnTop ? "top" : "bottom"} screen and draws its 3D, and the picture is captured into a bank. ` +
            `The ${mainOnTop ? "bottom" : "top"} screen shows the capture from frame ${frame - 1}, so each screen gets a new picture every second frame.`
          : `Frame ${frame}: the main engine draws the top screen's 3D, new every frame. The bottom screen has no 3D.`;
      } });

    function tick(now) {
      if (playing && host.isConnected && now - last >= (slow ? 160 : 1000 / 60)) { last = now; frame++; canvas.redraw(); }
      requestAnimationFrame(tick);
    }
    const step = d => { playing = false; play.set(false); frame = Math.max(1, frame + d); canvas.redraw(); };
    const play = dsw.toggle({ label: "Play", onChange: v => { playing = v; } });

    host.append(
      h("p", { class: "dsw-title", text: "3D on both screens" }),
      dsw.choice({ label: "3D on", value: "both", options: [
        { value: "one", label: "the top screen" },
        { value: "both", label: "both screens, by capture" }],
        onChange: v => { both = v === "both"; canvas.redraw(); } }),
      h("div", { class: "dsw-row" },
        h("button", { type: "button", text: "← frame", onclick: () => step(-1) }),
        h("button", { type: "button", text: "frame →", onclick: () => step(1) }),
        play,
        dsw.toggle({ label: "Slowed down", checked: true, onChange: v => { slow = v; } })),
      canvas,
      caption);
    requestAnimationFrame(tick);
  });
})();
