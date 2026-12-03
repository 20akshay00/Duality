// Crowded lines (onboarding chapter 5): a game screen drawn line by line the way a 2D engine draws
// sprites. For each line it goes through the sprite table from the front, adds up what each sprite
// crossing the line costs, and draws that sprite's row of pixels only while the total is within the
// line's budget. A formation of enemies bobs over a turning boss; when the enemies spin too
// (affine, double size: far more time each), the sprites at the back of the table lose strips.
// Beside the screen, each line's total against the budget.
//
// Budget and costs are the Game Boy Advance's, from GBATEK ("LCD OBJ - Overview"): 1210 cycles a
// line; a sprite costs its box's width, or 10 + 2 x its double-size width when affine. The DS's
// aren't documented: data-budget takes the measured figure (examples/course/05-sprites).
//
//     <div data-widget="line-budget" data-budget="1210"></div>

(function () {
  "use strict";

  const GRAPH = 72, W = 256 + 8 + GRAPH, H = 192;

  // A sprite's picture, drawn once into a small canvas of its own.
  function picture(size, paint) {
    const c = document.createElement("canvas");
    c.width = c.height = size;
    paint(c.getContext("2d"), size);
    return c;
  }

  dsw.define("line-budget", (host, options) => {
    const { h } = dsw;
    const budget = Number(options.budget) || 1210;
    let enemies = 24, spin = false, boss = true, paused = false, t = 0;
    const caption = h("p", { "aria-live": "off" });

    const enemyImage = picture(32, (g, s) => {
      g.fillStyle = "#ee7fac";
      g.beginPath(); g.moveTo(16, 2); g.lineTo(30, 14); g.lineTo(24, 30); g.lineTo(8, 30); g.lineTo(2, 14); g.closePath(); g.fill();
      g.fillStyle = "#151a2a"; g.fillRect(10, 13, 4, 4); g.fillRect(18, 13, 4, 4);
    });
    const bossImage = picture(64, g => {
      g.fillStyle = "#6a4ce2"; g.fillRect(4, 12, 56, 40);
      g.fillStyle = "#9d86f0"; g.fillRect(12, 4, 40, 56);
      g.fillStyle = "#f2a600"; g.fillRect(26, 26, 12, 12);
    });
    const shipImage = picture(16, g => {
      g.fillStyle = "#e8ecf4";
      g.beginPath(); g.moveTo(8, 0); g.lineTo(15, 15); g.lineTo(8, 11); g.lineTo(1, 15); g.closePath(); g.fill();
    });
    // A turned picture in its double-size box (the hardware's double size), redrawn each frame.
    function turned(image, angle) {
      const s = image.width * 2;
      return picture(s, g => { g.translate(s / 2, s / 2); g.rotate(angle); g.drawImage(image, -image.width / 2, -image.height / 2); });
    }

    // The sprite table this frame, front first: the ship, the enemies, the boss at the back.
    function table() {
      const list = [{ image: shipImage, x: 120, y: 168, affine: false }];
      const enemyPic = spin ? turned(enemyImage, t * 0.05) : enemyImage; // one shared rotation setting
      for (let i = 0; i < enemies; i++) {
        const row = Math.floor(i / 8), col = i % 8;
        const y = 34 + row * 34 + Math.sin(t * 0.03 + row * 2.1) * 22;
        const x = 8 + col * 30 + Math.sin(t * 0.02) * 6;
        list.push({ image: enemyPic, x: spin ? x - 16 : x, y: spin ? y - 16 : y, affine: spin });
      }
      if (boss) list.push({ image: turned(bossImage, t * 0.012), x: 64, y: 40 + Math.sin(t * 0.017) * 24, affine: true });
      return list;
    }
    // GBATEK's cost: the box's width; affine 10 + 2 x the (double-size) box's width.
    const costOf = s => s.affine ? 10 + 2 * s.image.width : s.image.width;

    const canvas = dsw.pixelCanvas({ width: W, height: H, maxScale: 2, label: "A game screen drawn line by line, and each line's sprite time",
      draw(ctx) {
        const sprites = table(), bad = dsw.colour(host, "--dsw-bad"), ok = dsw.colour(host, "--dsw-series-1");
        ctx.fillStyle = "#151a2a";
        ctx.fillRect(0, 0, 256, H);
        ctx.fillStyle = dsw.colour(host, "--dsw-panel") || "#eee";
        ctx.fillRect(256, 0, W - 256, H);
        let overLines = 0;
        for (let y = 0; y < H; y++) {
          let total = 0, lineLost = false;
          for (const s of sprites) {
            const row = y - Math.round(s.y);
            if (row < 0 || row >= s.image.height) continue;
            total += costOf(s);
            if (total <= budget) ctx.drawImage(s.image, 0, row, s.image.width, 1, Math.round(s.x), y, s.image.width, 1);
            else lineLost = true;
          }
          if (lineLost) overLines++;
          // The graph: this line's total, the budget at three quarters of the graph's width.
          const scale = (GRAPH * 0.75) / budget, len = Math.min(GRAPH, total * scale);
          ctx.fillStyle = total > budget ? bad : ok;
          ctx.fillRect(264, y, len, 1);
        }
        ctx.fillStyle = dsw.colour(host, "--dsw-ink") || "#000";
        ctx.fillRect(264 + GRAPH * 0.75, 0, 1, H);
        caption.textContent = overLines
          ? overLines + " of 192 lines have more sprite work than fits (red in the graph). On those lines the sprites furthest back in the table lose their strip."
          : "Every line fits in its budget, so every sprite is drawn whole.";
      } });

    function tick() {
      if (!paused && host.isConnected) { t++; canvas.redraw(); }
      requestAnimationFrame(tick);
    }

    host.append(
      h("p", { class: "dsw-title", text: "Crowded lines" }),
      h("div", { class: "dsw-row" },
        dsw.slider({ label: "Enemies", min: 0, max: 32, value: enemies, onInput: v => { enemies = v; canvas.redraw(); } }),
        dsw.toggle({ label: "Enemies spin", onChange: v => { spin = v; canvas.redraw(); } }),
        dsw.toggle({ label: "Boss", checked: true, onChange: v => { boss = v; canvas.redraw(); } }),
        dsw.toggle({ label: "Pause", onChange: v => { paused = v; } })),
      canvas,
      dsw.legend([
        { label: "a line's sprite time", swatch: "var(--dsw-series-1)" },
        { label: "more than the line has", swatch: "var(--dsw-bad)" },
      ]),
      caption);
    requestAnimationFrame(tick);
  });
})();
