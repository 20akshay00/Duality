// A frame's polygons (onboarding chapter 8): balls on a floor drawn by a small software model of
// the DS's 3D, with the hardware's two memories for a frame's geometry: 2048 polygons and 6144
// vertices. Polygons go in in the order they are sent (the scene tree's order, which here isn't
// front to back); back faces and polygons off the screen are never stored; once either memory is
// full, every polygon after is dropped. So the balls sent last get holes, then vanish, and as the
// camera turns the number kept changes, so they flicker.
//
// The sharing rule follows duality's PC geometry engine (platform/pc/ds_display/polygon_list.h): a polygon of
// a strip that follows a kept polygon of the same strip stores two new vertices; any other quad
// stores four and a triangle three. Spheres are built like render/3d/primitive_meshes.cpp's
// SphereMesh: triangles at the poles, quad strips between, one strip per ring.
//
//     <div data-widget="polygon-budget"></div>

(function () {
  "use strict";

  const W = 256, H = 192;
  const MAX_POLYGONS = 2048, MAX_VERTICES = 6144;
  const COLS = 8, ROWS = 5, SPACING = 1.35, RADIUS = 0.55;
  const BALL_COLOURS = ["#ee7fac", "#7fb8ee", "#f2b84b", "#8fd694", "#b39df0", "#f08a6c"];

  // One ball's polygons around the origin, ring by ring: [{strip, corners: [[x,y,z], ...]}].
  function sphere(segments, rings) {
    const point = (i, j) => {
      const phi = Math.PI * j / rings, theta = 2 * Math.PI * i / segments;
      return [Math.sin(phi) * Math.cos(theta), Math.cos(phi), Math.sin(phi) * Math.sin(theta)];
    };
    const polygons = [];
    for (let j = 0; j < rings; j++)
      for (let i = 0; i < segments; i++) {
        const a = point(i, j), b = point(i + 1, j), c = point(i + 1, j + 1), d = point(i, j + 1);
        if (j === 0) polygons.push({ strip: -1, corners: [a, c, d] });                  // top cap
        else if (j === rings - 1) polygons.push({ strip: -1, corners: [a, b, c] });     // bottom cap
        else polygons.push({ strip: j, corners: [a, b, c, d] });
      }
    return polygons;
  }

  // A fixed shuffle, so the balls are sent in an order that has nothing to do with depth.
  function sendOrder(n) {
    const order = [...Array(n).keys()];
    let seed = 7;
    for (let i = n - 1; i > 0; i--) {
      seed = (seed * 1103515245 + 12345) & 0x7fffffff;
      const k = seed % (i + 1);
      [order[i], order[k]] = [order[k], order[i]];
    }
    return order;
  }

  function shade(hex, light) {
    const n = parseInt(hex.slice(1), 16), f = 0.35 + 0.65 * Math.max(0, light);
    const r = Math.round(((n >> 16) & 255) * f), g = Math.round(((n >> 8) & 255) * f), b = Math.round((n & 255) * f);
    return `rgb(${r},${g},${b})`;
  }

  dsw.define("polygon-budget", (host) => {
    const { h } = dsw;
    let balls = 12, detail = "16x8", turning = true, showDropped = false, angle = 0.6;
    let shape = sphere(16, 8);
    const order = sendOrder(COLS * ROWS);
    const caption = h("p", { "aria-live": "off" });

    // Camera: orbiting the grid's centre, looking slightly down.
    function camera() {
      const dist = 9.5, elev = 0.5;
      const eye = [Math.sin(angle) * Math.cos(elev) * dist, Math.sin(elev) * dist, Math.cos(angle) * Math.cos(elev) * dist];
      const fwd = eye.map(v => -v / dist);
      const right = [Math.cos(angle), 0, -Math.sin(angle)];
      const up = [right[1] * fwd[2] - right[2] * fwd[1], right[2] * fwd[0] - right[0] * fwd[2], right[0] * fwd[1] - right[1] * fwd[0]];
      return { eye, fwd, right, up };
    }
    function project(cam, p) {
      const d = [p[0] - cam.eye[0], p[1] - cam.eye[1], p[2] - cam.eye[2]];
      const z = d[0] * cam.fwd[0] + d[1] * cam.fwd[1] + d[2] * cam.fwd[2];
      const x = d[0] * cam.right[0] + d[1] * cam.right[1] + d[2] * cam.right[2];
      const y = d[0] * cam.up[0] + d[1] * cam.up[1] + d[2] * cam.up[2];
      const f = 150; // about 65 degrees high
      return [W / 2 + f * x / z, H / 2 - f * y / z, z];
    }
    // Twice the signed area on the screen; positive when the corners turn the front way.
    function area(pts) {
      let s = 0;
      for (let i = 0; i < pts.length; i++) {
        const a = pts[i], b = pts[(i + 1) % pts.length];
        s += a[0] * b[1] - b[0] * a[1];
      }
      return s;
    }
    const offScreen = pts => pts.every(p => p[0] < 0) || pts.every(p => p[0] >= W) ||
      pts.every(p => p[1] < 0) || pts.every(p => p[1] >= H);

    const light = (() => { const v = [-0.5, 0.8, 0.4], l = Math.hypot(...v); return v.map(x => x / l); })();

    const canvas = dsw.pixelCanvas({ width: W, height: H, maxScale: 3, label: "Balls on a floor, drawn with the DS's polygon and vertex limits",
      draw(ctx) {
        const cam = camera();
        ctx.fillStyle = "#151a2a";
        ctx.fillRect(0, 0, W, H);
        // The floor, sent first (one quad), so it's always kept.
        const half = [COLS * SPACING / 2 + 0.6, ROWS * SPACING / 2 + 0.6];
        const floor = [[-half[0], -RADIUS, -half[1]], [half[0], -RADIUS, -half[1]], [half[0], -RADIUS, half[1]], [-half[0], -RADIUS, half[1]]].map(p => project(cam, p));
        ctx.fillStyle = "#3a4058";
        ctx.beginPath(); floor.forEach((p, i) => i ? ctx.lineTo(p[0], p[1]) : ctx.moveTo(p[0], p[1])); ctx.fill();

        let polygons = 1, vertices = 4, sentPolygons = 1, dropped = 0, droppedBalls = new Set();
        const kept = [], lost = [];
        for (let n = 0; n < balls; n++) {
          const index = order[n], col = index % COLS, row = Math.floor(index / COLS);
          const centre = [(col - (COLS - 1) / 2) * SPACING, 0, (row - (ROWS - 1) / 2) * SPACING];
          const colour = BALL_COLOURS[index % BALL_COLOURS.length];
          let lastKeptStrip = null;
          for (const poly of shape) {
            const world = poly.corners.map(c => [centre[0] + c[0] * RADIUS, centre[1] + c[1] * RADIUS, centre[2] + c[2] * RADIUS]);
            const pts = world.map(p => project(cam, p));
            sentPolygons++;
            if (area(pts) >= 0 || offScreen(pts)) { lastKeptStrip = null; continue; } // never stored
            const cost = poly.strip >= 0 && lastKeptStrip === poly.strip ? 2 : poly.corners.length;
            const depth = pts.reduce((s, p) => s + p[2], 0) / pts.length;
            if (polygons + 1 > MAX_POLYGONS || vertices + cost > MAX_VERTICES) {
              dropped++; droppedBalls.add(n); lost.push({ pts, depth }); lastKeptStrip = null; continue;
            }
            polygons++; vertices += cost; lastKeptStrip = poly.strip;
            // Flat shading from the polygon's normal (the sphere's direction at its middle).
            const mid = poly.corners.reduce((s, c) => [s[0] + c[0], s[1] + c[1], s[2] + c[2]], [0, 0, 0]);
            const len = Math.hypot(...mid);
            kept.push({ pts, depth, fill: shade(colour, (mid[0] * light[0] + mid[1] * light[1] + mid[2] * light[2]) / len) });
          }
        }
        // The DS sorts by depth with its depth buffer; far first gives the same picture for balls.
        kept.sort((a, b) => b.depth - a.depth);
        for (const k of kept) {
          ctx.fillStyle = k.fill;
          ctx.beginPath(); k.pts.forEach((p, i) => i ? ctx.lineTo(p[0], p[1]) : ctx.moveTo(p[0], p[1])); ctx.closePath(); ctx.fill();
          ctx.strokeStyle = k.fill; ctx.lineWidth = 0.6; ctx.stroke(); // close the hairline gaps between polygons
        }
        if (showDropped) {
          ctx.strokeStyle = dsw.colour(host, "--dsw-bad") || "#e0457b";
          ctx.lineWidth = 0.7;
          for (const k of lost) { ctx.beginPath(); k.pts.forEach((p, i) => i ? ctx.lineTo(p[0], p[1]) : ctx.moveTo(p[0], p[1])); ctx.closePath(); ctx.stroke(); }
        }
        caption.textContent = dropped
          ? `${polygons} polygons and ${vertices} vertices kept, and ${dropped} dropped because ${polygons >= MAX_POLYGONS ? "polygon" : "vertex"} memory was full. ` +
            `The ${droppedBalls.size} ball${droppedBalls.size === 1 ? "" : "s"} sent last ${droppedBalls.size === 1 ? "is" : "are"} missing faces, wherever ${droppedBalls.size === 1 ? "it stands" : "they stand"}.`
          : `${polygons} of ${MAX_POLYGONS} polygons and ${vertices} of ${MAX_VERTICES} vertices kept, out of ${sentPolygons} polygons sent. The back halves were never stored, so everything fits.`;
      } });

    function tick() {
      if (turning && host.isConnected) { angle += 0.006; canvas.redraw(); }
      requestAnimationFrame(tick);
    }

    host.append(
      h("p", { class: "dsw-title", text: "A frame's polygons" }),
      h("div", { class: "dsw-row" },
        dsw.slider({ label: "Balls", min: 1, max: COLS * ROWS, value: balls, onInput: v => { balls = v; canvas.redraw(); } }),
        dsw.choice({ label: "Each ball", value: detail, options: [
          { value: "8x4", label: "8 × 4 (32 polygons)" },
          { value: "16x8", label: "16 × 8 (128, a SphereMesh)" },
          { value: "24x12", label: "24 × 12 (288)" },
          { value: "32x16", label: "32 × 16 (512)" }],
          onChange: v => { detail = v; const [s, r] = v.split("x").map(Number); shape = sphere(s, r); canvas.redraw(); } })),
      h("div", { class: "dsw-row" },
        dsw.toggle({ label: "Turn the camera", checked: true, onChange: v => { turning = v; } }),
        dsw.toggle({ label: "Outline what was dropped", onChange: v => { showDropped = v; canvas.redraw(); } })),
      canvas,
      caption);
    requestAnimationFrame(tick);
  });
})();
