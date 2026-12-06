// Memory over a game's life (onboarding chapter 10): the same spawns and frees, once on a heap
// (malloc's way, first fit) and once in duality's scene memory (the scene's nodes and a boss laid
// out when the scene loads, then a ScenePool per kind of object, its slots taken at load too).
// The heap fragments until a large object is refused with memory free; the pools can't
// fragment, and a burst past a pool's size stops the game with ScenePool's message
// (duality/nodes/tree/scene_pool.cpp; keep the two the same).
// A model: sizes are rounded for the picture, and a real malloc is cleverer than first fit, though
// not enough to avoid this.
//
//     <div data-widget="heap-vs-pool"></div>

(function () {
  "use strict";
  const KB = 1024;
  const TOTAL = 33 * KB;
  const SCENE = 4 * KB, BOSS = 6 * KB;
  const KINDS = {
    bullet: { bytes: KB / 2, capacity: 12, weight: 0.6, swatch: "--dsw-series-1" },
    enemy: { bytes: 1.5 * KB, capacity: 6, weight: 0.25, swatch: "--dsw-series-3" },
    explosion: { bytes: 2.5 * KB, capacity: 3, weight: 0.15, swatch: "--dsw-series-4" },
  };

  // A small seeded generator, so every reader sees the same game.
  function random(seed) {
    let s = seed >>> 0;
    return () => { s = (s + 0x6d2b79f5) >>> 0; let t = s; t = Math.imul(t ^ (t >>> 15), t | 1);
      t ^= t + Math.imul(t ^ (t >>> 7), t | 61); return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
  }

  // --- The model --------------------------------------------------------------------------------
  function makeWorld() {
    const rand = random(10);
    let next = 1;
    const heap = [];     // {start, bytes, kind, id}, sorted by start
    const pools = {};    // kind -> {start, slots: [id or 0]}
    const live = [];     // {id, kind}
    const world = { heap, pools, live, stopped: "", bossOnHeap: false, heapRefusals: 0 };

    function heapAlloc(bytes, kind, id) { // first fit
      let at = 0;
      for (let i = 0; i <= heap.length; i++) {
        const end = i < heap.length ? heap[i].start : TOTAL;
        if (end - at >= bytes) { heap.splice(i, 0, { start: at, bytes, kind, id }); return true; }
        if (i < heap.length) at = heap[i].start + heap[i].bytes;
      }
      return false;
    }
    world.gaps = () => {
      const gaps = [];
      let at = 0;
      for (const b of heap.concat([{ start: TOTAL, bytes: 0 }])) { if (b.start > at) gaps.push(b.start - at); at = b.start + b.bytes; }
      return { free: gaps.reduce((a, b) => a + b, 0), largest: Math.max(0, ...gaps) };
    };

    // The scene loads: both put its nodes first; duality also places the boss and every pool.
    heapAlloc(SCENE, "scene", 0);
    let at = SCENE + BOSS;
    for (const k in KINDS) { pools[k] = { start: at, slots: new Array(KINDS[k].capacity).fill(0) }; at += KINDS[k].bytes * KINDS[k].capacity; }

    world.spawn = kind => {
      const id = next++;
      const pool = pools[kind], slot = pool.slots.indexOf(0);
      if (slot < 0) {
        world.stopped = "ScenePool '" + kind + "' is full: " + pool.slots.length + " of " + pool.slots.length +
          " instances in use (raise its capacity, or queueFree instances sooner)";
        return false;
      }
      pool.slots[slot] = id;
      if (!heapAlloc(KINDS[kind].bytes, kind, id)) world.heapRefusals++;
      live.push({ id, kind });
      return true;
    };
    world.free = index => {
      const { id, kind } = live.splice(index, 1)[0];
      const pool = pools[kind];
      pool.slots[pool.slots.indexOf(id)] = 0;
      const h = heap.findIndex(b => b.id === id);
      if (h >= 0) heap.splice(h, 1);
    };
    // A well-behaved game: never more of a kind alive than its pool holds.
    world.play = steps => {
      for (let n = 0; n < steps && !world.stopped; n++) {
        let r = rand(), kind = "bullet";
        for (const k in KINDS) { if (r < KINDS[k].weight) { kind = k; break; } r -= KINDS[k].weight; }
        const count = live.filter(o => o.kind === kind).length;
        if (count < KINDS[kind].capacity && rand() < 0.8) world.spawn(kind);
        else if (live.length) world.free(Math.floor(rand() * live.length));
      }
    };
    world.loadBoss = () => (world.bossOnHeap = world.bossOnHeap || heapAlloc(BOSS, "boss", -1));
    return world;
  }

  if (typeof dsw === "undefined") { if (typeof module !== "undefined") module.exports = { makeWorld, KB, BOSS }; return; }

  // --- Drawing ----------------------------------------------------------------------------------
  dsw.define("heap-vs-pool", host => {
    const { h } = dsw;
    let world = makeWorld(), message = "";
    const swatch = kind => kind === "scene" ? "--dsw-series-7" : kind === "boss" ? "--dsw-series-5" : KINDS[kind].swatch;

    function strip(label) {
      const bar = h("div", { class: "dsw-hp-strip", role: "img", "aria-label": label });
      const caption = h("p", { class: "dsw-small", "aria-live": "off" });
      return { el: h("div", { class: "dsw-hp-row" }, h("p", { class: "dsw-hp-label", text: label }), bar, caption), bar, caption };
    }
    function block(start, bytes, kind, outline) {
      return h("span", { class: "dsw-hp-block" + (outline ? " slot" : ""),
        "--left": (start / TOTAL * 100) + "%", "--width": (bytes / TOTAL * 100) + "%", "--swatch": "var(" + swatch(kind) + ")" });
    }
    const heapStrip = strip("On a heap (malloc and free)");
    const poolStrip = strip("In duality's scene memory");
    const note = h("p", { class: "dsw-sm-message", "aria-live": "polite" });

    function draw() {
      heapStrip.bar.textContent = "";
      for (const b of world.heap) heapStrip.bar.append(block(b.start, b.bytes, b.kind));
      const g = world.gaps();
      heapStrip.caption.textContent = dsw.size(g.free) + " free in total; the largest gap is " + dsw.size(g.largest) + ".";

      poolStrip.bar.textContent = "";
      poolStrip.bar.append(block(0, SCENE, "scene"), block(SCENE, BOSS, "boss"));
      let used = SCENE + BOSS;
      for (const k in world.pools) {
        const p = world.pools[k], bytes = KINDS[k].bytes;
        p.slots.forEach((id, i) => poolStrip.bar.append(block(p.start + i * bytes, bytes, k, !id)));
        used += bytes * p.slots.length;
      }
      poolStrip.caption.textContent = world.stopped ? "Stopped." :
        dsw.size(used) + " laid out when the scene loaded, " + world.live.length + " objects alive.";
      note.textContent = message;
      note.classList.toggle("dsw-bad-text", /refused|stopped/i.test(message));
    }

    const button = (text, fn) => h("button", { type: "button", text, onclick: () => { fn(); draw(); } });
    const play = button("Play for a while", () => {
      if (world.stopped) return;
      const before = world.heapRefusals;
      world.play(60);
      const refused = world.heapRefusals - before;
      message = refused ? "The heap refused " + refused + (refused > 1 ? " spawns" : " spawn") +
        " (malloc returned nothing), which duality's pools had room for." : "";
    });
    const boss = button("The boss arrives (6 KB)", () => {
      if (world.stopped) return;
      const g = world.gaps();
      message = world.loadBoss()
        ? "The heap found room for the boss this time. Play on and try again."
        : "The heap refused the boss: " + dsw.size(g.free) + " is free, but no gap is 6 KB long. In " +
          "duality the boss was given its place when the scene loaded.";
    });
    const burst = button("A burst of 13 bullets", () => {
      if (world.stopped) return;
      for (let n = 0; n < 13 && !world.stopped; n++) world.spawn("bullet");
      message = world.stopped ? "duality stopped the game: “" + world.stopped + "”." :
        "All 13 bullets fit.";
    });
    const again = button("Start again", () => { world = makeWorld(); message = ""; });

    host.append(h("p", { class: "dsw-title", text: "One game's memory, two ways" }),
      h("div", { class: "dsw-row" }, play, boss, burst, again),
      heapStrip.el, poolStrip.el, note,
      dsw.legend([
        { label: "the scene's nodes", swatch: "var(--dsw-series-7)" }, { label: "the boss", swatch: "var(--dsw-series-5)" },
        { label: "bullets", swatch: "var(--dsw-series-1)" }, { label: "enemies", swatch: "var(--dsw-series-3)" },
        { label: "explosions", swatch: "var(--dsw-series-4)" }, { label: "a free slot (outlined)" },
      ]));
    draw();
  });
})();
