// Rotation settings (onboarding chapter 5): a turret firing bullets, each a sprite turned to the
// way it flies. Bullets flying the same way share one of the screen's 32 rotation settings (the
// renderer shares identical matrices); with "any angle" nearly every bullet needs its own, and past
// 32 the rest are drawn upright, as duality does. duality hands the settings out from the front of
// the sprite table, and the newest bullet is in front, so it's the oldest bullets that lose theirs.
// Numbers: site/onboarding/numbers.md, "Sprites".
//
//     <div data-widget="rotation-settings"></div>

(function () {
  "use strict";

  const SETTINGS = 32, SPEED = 1.5, EVERY = 1; // pixels a frame; a bullet every frame

  dsw.define("rotation-settings", host => {
    const { h } = dsw;
    let directions = 8, paused = false, bullets = [], frame = 0, aim = 0;
    const settings = dsw.counter({ label: "Rotation settings in use", limit: SETTINGS });
    const caption = h("p", { "aria-live": "off" });

    // The way the next bullet flies: the turret sweeps round, and the bullet takes the nearest of
    // the allowed directions (any angle: exactly where the turret points).
    function nextAngle() {
      aim += 0.25; // radians a bullet: a few turns of the sweep are on screen, so every direction is in use
      if (directions === 0) return aim % (2 * Math.PI);
      const step = 2 * Math.PI / directions;
      return (Math.round(aim / step) % directions) * step;
    }

    function step() {
      if (++frame % EVERY === 0) bullets.push({ x: 128, y: 96, angle: nextAngle() });
      for (const b of bullets) { b.x += Math.cos(b.angle) * SPEED; b.y += Math.sin(b.angle) * SPEED; }
      bullets = bullets.filter(b => b.x > -8 && b.x < 264 && b.y > -8 && b.y < 200);
    }

    // Settings handed out newest bullet first; a bullet whose angle is already taken shares it.
    function assign() {
      const given = new Map();
      let upright = 0;
      for (let i = bullets.length - 1; i >= 0; i--) {
        const b = bullets[i], key = b.angle.toFixed(4);
        if (!given.has(key) && given.size < SETTINGS) given.set(key, true);
        b.turned = given.has(key);
        if (!b.turned) upright++;
      }
      return { used: given.size, wanted: new Set(bullets.map(b => b.angle.toFixed(4))).size, upright };
    }

    const canvas = dsw.pixelCanvas({ width: 256, height: 192, maxScale: 2, label: "A turret firing bullets",
      draw(ctx) {
        ctx.fillStyle = "#151a2a";
        ctx.fillRect(0, 0, 256, 192);
        const good = dsw.colour(host, "--dsw-series-1"), bad = dsw.colour(host, "--dsw-series-2");
        for (const b of bullets) {
          ctx.save();
          ctx.translate(b.x, b.y);
          ctx.rotate(b.turned ? b.angle : 0); // upright: pointing right, whichever way it flies
          ctx.fillStyle = b.turned ? good : bad;
          ctx.beginPath();
          ctx.moveTo(6, 0); ctx.lineTo(-4, -3); ctx.lineTo(-2, 0); ctx.lineTo(-4, 3); ctx.closePath();
          ctx.fill();
          ctx.restore();
        }
        ctx.fillStyle = "#e8ecf4";
        ctx.beginPath(); ctx.arc(128, 96, 6, 0, 2 * Math.PI); ctx.fill();
      } });

    function show() {
      const r = assign();
      settings.set(r.wanted);
      caption.textContent = bullets.length + " bullets in " + r.wanted + (r.wanted === 1 ? " direction" : " directions") +
        (r.upright ? ". The settings ran out, so " + r.upright + " of the oldest are drawn pointing right, whichever way they fly." :
          ", so they need " + r.used + (r.used === 1 ? " setting." : " settings."));
      canvas.redraw();
    }

    function tick() {
      if (!paused && host.isConnected) { step(); show(); }
      requestAnimationFrame(tick);
    }

    host.append(
      h("p", { class: "dsw-title", text: "Rotation settings" }),
      h("div", { class: "dsw-row" },
        dsw.choice({ label: "Directions", value: 8, onChange: v => { directions = Number(v); bullets = []; },
          options: [{ value: 8, label: "8" }, { value: 16, label: "16" }, { value: 32, label: "32" }, { value: 0, label: "any angle" }] }),
        dsw.toggle({ label: "Pause", onChange: v => { paused = v; } })),
      settings, canvas,
      dsw.legend([
        { label: "turned", swatch: "var(--dsw-series-1)" },
        { label: "drawn upright: no setting left", swatch: "var(--dsw-series-2)" },
      ]),
      caption);
    for (let i = 0; i < 400; i++) step(); // start with the screen already full
    show();
    requestAnimationFrame(tick);
  });
})();
