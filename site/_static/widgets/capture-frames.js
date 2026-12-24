// 3D on both screens (onboarding chapter 8): the DS's one 3D engine draws one picture a frame. With
// duality's "3DDual" recipe it draws the two screens' scenes by turns, and each picture is captured
// into a VRAM bank. Each 2D engine keeps its screen. Two turning shapes, stepped a frame at a time or
// played (slowed down if wanted), show where each screen's picture comes from and how the motion goes
// in double steps.
//
// The scheme is platform/nds/platform.cpp's, "Dual-screen 3D" (docs/learning/3d.html section 6): on even frames the
// top screen shows the 3D live, on odd ones the capture of the frame before. The bottom screen only
// shows captures, and a picture being captured can't be shown yet, so each of its pictures is on the
// two frames after the one that drew it.
//
//     <div data-widget="capture-frames"></div>

(function () {
  "use strict";

  const W = 256, H = 192, GAP = 10;
  const FIRST = 2; // the first frame with a capture for the bottom screen (frame 1's)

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
    let both = true, playing = false, slow = true, frame = FIRST, last = 0;
    const caption = h("p", { "aria-live": "polite" });
    const spin = f => f * 0.09; // a fast turn, so the steps show

    const canvas = dsw.pixelCanvas({ width: W, height: 2 * H + GAP, maxScale: 2, label: "The two screens, frame by frame",
      draw(ctx) {
        const drawsTop = !both || frame % 2 === 0;
        const ink = dsw.colour(host, "--dsw-panel") || "#eee";
        ctx.fillStyle = ink; ctx.fillRect(0, H, W, GAP);
        // Which frame's picture each screen shows.
        const topFrame = both ? (frame % 2 === 0 ? frame : frame - 1) : frame;
        const bottomFrame = both ? (frame % 2 === 1 ? frame - 2 : frame - 1) : -1;
        for (const [y, shown, colour, live] of [[0, topFrame, "#ee7fac", drawsTop], [H + GAP, bottomFrame, "#7fb8ee", false]]) {
          ctx.fillStyle = "#151a2a"; ctx.fillRect(0, y, W, H);
          ctx.font = "11px sans-serif"; ctx.textBaseline = "top"; ctx.fillStyle = "#e8ecf4";
          if (shown < 0) {
            ctx.fillText("2D only, no 3D", 8, y + 8);
            continue;
          }
          shape(ctx, W / 2, y + H / 2 + 6, 60, 10, spin(shown), colour);
          ctx.fillText(live ? `Live from the 3D engine (frame ${frame})` : `Capture of frame ${shown}`, 8, y + 8);
        }
        caption.textContent = both
          ? (drawsTop
            ? `Frame ${frame}: the 3D engine draws the top screen's scene, which is shown live and captured. ` +
              `The bottom screen shows the capture of frame ${bottomFrame}.`
            : `Frame ${frame}: the 3D engine draws the bottom screen's scene into a capture, to be shown from the next frame on. ` +
              `Meanwhile both screens show captures, the top one frame ${topFrame}'s and the bottom one frame ${bottomFrame}'s.`)
          : `Frame ${frame}: the 3D engine draws the top screen's scene, new every frame. The bottom screen has no 3D.`;
      } });

    function tick(now) {
      if (playing && host.isConnected && now - last >= (slow ? 160 : 1000 / 60)) { last = now; frame++; canvas.redraw(); }
      requestAnimationFrame(tick);
    }
    const step = d => { playing = false; play.set(false); frame = Math.max(FIRST, frame + d); canvas.redraw(); };
    const play = dsw.toggle({ label: "Play", onChange: v => { playing = v; } });

    host.append(
      h("p", { class: "dsw-title", text: "3D on both screens" }),
      dsw.choice({ label: "3D on", value: "both", options: [
        { value: "one", label: "the top screen" },
        { value: "both", label: "both screens, by turns" }],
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
