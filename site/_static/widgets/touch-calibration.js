// The touch screen and its calibration (onboarding chapter 11). The panel reports two 12-bit numbers,
// not pixels; libnds turns them into pixels with the two calibration touches the firmware keeps from
// System Settings (GBATEK, "DS Firmware User Settings": a raw reading and the pixel it belongs to,
// for two points). If those touches were made beside the crosses, every later reading is moved by
// the same amount, and a tap presses the button next to the one under the stylus. The top screen has
// no panel at all.
//
//     <div data-widget="touch-calibration"></div>

(function () {
  "use strict";
  const W = 256, H = 192;
  const RAW_LEFT = 256, RAW_TOP = 352, RAW_PER_PIXEL_X = 14, RAW_PER_PIXEL_Y = 18; // a model of the panel
  const CROSS1 = [32, 24], CROSS2 = [224, 168];                                      // where System Settings asks for taps
  const BUTTONS = [
    { name: "Save", x: 40, y: 80, w: 84, h: 32 },
    { name: "Erase save", x: 132, y: 80, w: 84, h: 32 },
  ];

  dsw.define("touch-calibration", host => {
    const { h } = dsw;
    let offset = 0;                 // how far right of the crosses the calibration taps were, in pixels
    let stylus = null, reported = null, pressedName = null;

    const rawX = x => Math.round(RAW_LEFT + x * RAW_PER_PIXEL_X);
    const rawY = y => Math.round(RAW_TOP + y * RAW_PER_PIXEL_Y);
    // libnds's conversion: a straight line through the two stored (raw, pixel) pairs.
    function toPixel(raw, axis) {
      const toRaw = axis === 0 ? rawX : rawY;
      const shift = axis === 0 ? offset : 0;
      const raw1 = toRaw(CROSS1[axis] + shift), raw2 = toRaw(CROSS2[axis] + shift);
      return Math.round(CROSS1[axis] + (raw - raw1) * (CROSS2[axis] - CROSS1[axis]) / (raw2 - raw1));
    }
    const buttonAt = (x, y) => BUTTONS.find(b => x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h);

    function paintScreen(ctx, label) {
      ctx.fillStyle = dsw.colour(host, "--dsw-surface"); ctx.fillRect(0, 0, W, H);
      ctx.fillStyle = dsw.colour(host, "--dsw-muted");
      ctx.font = "12px sans-serif"; ctx.textAlign = "center"; ctx.textBaseline = "middle";
      ctx.fillText(label, W / 2, 20);
    }

    const top = dsw.pixelCanvas({ width: W, height: H, maxScale: 2, label: "The top screen",
      draw: ctx => paintScreen(ctx, "Top screen") });
    const bottom = dsw.pixelCanvas({ width: W, height: H, maxScale: 2, label: "The bottom screen with two buttons",
      draw: ctx => {
        paintScreen(ctx, "Bottom screen");
        for (const b of BUTTONS) {
          ctx.fillStyle = dsw.colour(host, b.name === pressedName ? "--dsw-series-2" : "--dsw-series-1");
          ctx.fillRect(b.x, b.y, b.w, b.h);
          ctx.fillStyle = "#fff"; ctx.font = "12px sans-serif";
          ctx.fillText(b.name, b.x + b.w / 2, b.y + b.h / 2);
        }
        const ink = dsw.colour(host, "--dsw-ink");
        if (stylus) {            // where the stylus touched: a ring
          ctx.strokeStyle = ink; ctx.lineWidth = 1.5;
          ctx.beginPath(); ctx.arc(stylus[0] + 0.5, stylus[1] + 0.5, 6, 0, 2 * Math.PI); ctx.stroke();
        }
        if (reported) {          // where the game was told it touched: a cross
          ctx.strokeStyle = dsw.colour(host, "--dsw-bad"); ctx.lineWidth = 2;
          const [x, y] = reported;
          ctx.beginPath(); ctx.moveTo(x - 5, y - 5); ctx.lineTo(x + 6, y + 6); ctx.moveTo(x + 6, y - 5); ctx.lineTo(x - 5, y + 6); ctx.stroke();
        }
      } });

    const readLine = h("p", { class: "dsw-small", "aria-live": "off" });
    const note = h("p", { class: "dsw-sm-message", "aria-live": "polite" });

    function pointOf(canvas, e) {
      const r = canvas.getBoundingClientRect();
      return [Math.max(0, Math.min(W - 1, Math.floor((e.clientX - r.left) / r.width * W))),
              Math.max(0, Math.min(H - 1, Math.floor((e.clientY - r.top) / r.height * H)))];
    }

    function tap(point) {
      stylus = point;
      const rx = rawX(point[0]), ry = rawY(point[1]);
      reported = [toPixel(rx, 0), toPixel(ry, 1)];
      const under = buttonAt(point[0], point[1]), hit = buttonAt(reported[0], reported[1]);
      pressedName = hit ? hit.name : null;
      readLine.textContent = "The panel reads " + rx + " and " + ry + " (12-bit numbers, not pixels). " +
        "The calibration turns them into pixel (" + reported[0] + ", " + reported[1] + ").";
      if (under && hit && under !== hit) {
        note.className = "dsw-sm-message dsw-bad-text";
        note.textContent = "You touched " + under.name + ", and the game pressed " + hit.name + ".";
      } else if (under && !hit) {
        note.className = "dsw-sm-message dsw-bad-text";
        note.textContent = "You touched " + under.name + ", and the game saw a tap beside it.";
      } else {
        note.className = "dsw-sm-message";
        note.textContent = hit ? "The game pressed " + hit.name + ", the button under the stylus." :
          "No button there.";
      }
      bottom.redraw();
    }

    bottom.style.cursor = "crosshair";
    bottom.addEventListener("pointerdown", e => tap(pointOf(bottom, e)));
    top.addEventListener("pointerdown", () => {
      note.className = "dsw-sm-message";
      note.textContent = "Nothing happens. The top screen has no touch panel, so the DS can't know you touched it.";
    });

    const slider = dsw.slider({ label: "Calibration taps, right of the crosses", min: 0, max: 24, step: 2, value: 0,
      format: v => v + " px",
      onInput: v => { offset = Number(v); if (stylus) tap(stylus); } });

    readLine.textContent = "Tap a button on the bottom screen.";
    host.append(h("p", { class: "dsw-title", text: "Tapping a button" }), slider,
      h("div", { class: "dsw-tc-screens" }, top, bottom), readLine, note,
      dsw.legend([{ label: "where the stylus touched (ring)", swatch: "var(--dsw-ink)" },
        { label: "where the game was told (cross)", swatch: "var(--dsw-bad)" }]));
  });
})();
