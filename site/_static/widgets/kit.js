// The widget kit (W-1 of docs/docs-site-plan.md): what every interactive demonstration on the
// docs site needs, as plain JavaScript without a framework.
//
// A page embeds a widget with one HTML line in its Markdown:
//
//     <div data-widget="vram-banks" data-recipe="3D">This demonstration needs JavaScript.</div>
//
// conf.py loads this file on every page. When the page has loaded, the kit finds each
// [data-widget] element, loads the widget's script from this folder (vram-banks.js) once, and
// calls the function the script gave dsw.define("vram-banks", fn) with the element and its data-
// attributes ({recipe: "3D"}). Classic scripts, not modules, so a built site also works opened
// from disk (file://), where browsers refuse to load modules.
//
// The parts (each returns the element it made, with methods to update it):
//   dsw.h(tag, attrs, ...children)   an element; attrs: class, text, style vars (--name), on<event>
//   dsw.choice(...), slider, toggle   controls; each calls back with the new value
//   dsw.counter(...)                  a value against a limit: a bar that fills, red past the limit
//   dsw.memoryMap(...)                blocks of memory side by side, width by size, clickable
//   dsw.pixelCanvas(...)              a canvas of DS pixels drawn at a whole-number scale
//   dsw.colour(el, "--dsw-series-1")  a colour from the theme, for canvas drawing
//   dsw.onTheme(fn)                   fn() when the reader switches light / dark (canvases redraw)
//   dsw.size(bytes)                   "16 KB", "1.5 KB", "512 B"

(function () {
  "use strict";
  const BASE = new URL(".", document.currentScript.src).href; // this folder
  const widgets = {};   // name -> mount function
  const waiting = {};   // name -> elements waiting for the script
  const requested = new Set();

  function define(name, mount) {
    widgets[name] = mount;
    for (const el of waiting[name] || []) mountOne(el, name);
    delete waiting[name];
  }

  function mountOne(el, name) {
    el.textContent = "";
    el.classList.add("dsw");
    try {
      widgets[name](el, Object.assign({}, el.dataset));
    } catch (e) {
      el.textContent = "This demonstration failed to start: " + e.message;
      console.error(e);
    }
    holdHeight(el);
  }

  // A widget's box never gets shorter while the reader uses it, so text that changes and wraps to
  // fewer lines doesn't make the page below jump. The box keeps the tallest height it has had at
  // the current width; when the width changes (window resized, sidebar toggled) it measures again.
  // kit.css also reserves room for changing text ([aria-live]), so the box rarely grows either.
  function holdHeight(el) {
    let width = 0, tallest = 0;
    new ResizeObserver(() => {
      const w = el.clientWidth;
      if (w !== width) { // a new width: wrapping changed, so forget the old height
        width = w;
        el.style.minHeight = "";
        tallest = 0;
      }
      const height = el.getBoundingClientRect().height;
      if (height > tallest) {
        tallest = height;
        el.style.minHeight = height + "px";
      }
    }).observe(el);
  }

  function mountAll() {
    for (const el of document.querySelectorAll("[data-widget]")) {
      const name = el.dataset.widget;
      if (widgets[name]) { mountOne(el, name); continue; }
      (waiting[name] = waiting[name] || []).push(el);
      if (requested.has(name)) continue;
      requested.add(name);
      const s = document.createElement("script");
      s.src = BASE + name + ".js";
      s.onerror = () => { for (const w of waiting[name] || []) w.textContent = "Missing widget: " + name; };
      document.head.appendChild(s);
    }
  }

  // --- Elements -----------------------------------------------------------------------------

  function h(tag, attrs, ...children) {
    const el = document.createElement(tag);
    for (const [k, v] of Object.entries(attrs || {})) {
      if (v === undefined || v === null || v === false) continue;
      if (k === "class") el.className = v;
      else if (k === "text") el.textContent = v;
      else if (k.startsWith("--")) el.style.setProperty(k, v);
      else if (k.startsWith("on")) el.addEventListener(k.slice(2), v);
      else el.setAttribute(k, v === true ? "" : v);
    }
    for (const c of children.flat()) if (c !== null && c !== undefined && c !== false)
      el.append(c instanceof Node ? c : String(c));
    return el;
  }

  function size(bytes) {
    if (bytes < 1024) return bytes + " B";
    const kb = bytes / 1024;
    return (Number.isInteger(kb) ? kb : kb.toFixed(1)) + " KB";
  }

  // --- Controls -----------------------------------------------------------------------------

  // A row of buttons, one pressed. options: [{value, label, title?, disabled?}].
  // Returns the row; row.set(value) presses another without calling back.
  function choice({ label, options, value, onChange }) {
    const row = h("span", { class: "dsw-choice", role: "group", "aria-label": label });
    let current = value;
    const buttons = options.map(o => {
      const b = h("button", { type: "button", text: o.label, title: o.title, disabled: o.disabled,
        onclick: () => { if (o.value === current) return; row.set(o.value); onChange && onChange(o.value); } });
      b.dataset.value = o.value;
      return b;
    });
    row.set = v => {
      current = v;
      for (const b of buttons) b.setAttribute("aria-pressed", String(b.dataset.value === String(v)));
    };
    row.append(...buttons);
    row.set(value);
    const wrap = h("span", { class: "dsw-row" }, label ? h("span", { class: "dsw-choice-label", text: label }) : null, row);
    wrap.set = row.set;
    return wrap;
  }

  // A labelled range input with its value beside it. format(value) -> the text shown.
  function slider({ label, min, max, step = 1, value, format = String, onInput }) {
    const input = h("input", { type: "range", min, max, step, value, "aria-label": label });
    const out = h("output", { text: format(value) });
    input.addEventListener("input", () => { const v = Number(input.value); out.textContent = format(v); onInput && onInput(v); });
    const el = h("label", { class: "dsw-slider" }, h("span", { text: label }), input, out);
    el.set = v => { input.value = v; out.textContent = format(v); };
    return el;
  }

  function toggle({ label, checked = false, onChange }) {
    const input = h("input", { type: "checkbox", checked });
    input.addEventListener("change", () => onChange && onChange(input.checked));
    const el = h("label", { class: "dsw-toggle" }, input, h("span", { text: label }));
    el.set = v => { input.checked = v; };
    return el;
  }

  // --- A counter against a limit --------------------------------------------------------------

  // counter({label, limit, format}).set(value): the bar fills to value / limit; past the limit
  // it turns red and the text says by how much (so colour is never the only sign).
  function counter({ label, limit, format = String }) {
    const value = h("span", { class: "dsw-meter-value" });
    const fill = h("span", { class: "dsw-meter-fill" });
    const el = h("div", { class: "dsw-meter", role: "meter", "aria-label": label, "aria-valuemin": 0 },
      h("div", { class: "dsw-meter-head" }, h("span", { text: label }), value),
      h("div", { class: "dsw-meter-track" }, fill));
    el.set = (v, newLimit) => {
      if (newLimit !== undefined) limit = newLimit;
      const over = v > limit;
      el.classList.toggle("over", over);
      fill.style.width = (limit > 0 ? Math.min(1, v / limit) * 100 : 0) + "%";
      value.textContent = format(v) + " of " + format(limit) + (over ? ", over by " + format(v - limit) : "");
      el.setAttribute("aria-valuenow", v);
      el.setAttribute("aria-valuemax", limit);
    };
    el.set(0);
    return el;
  }

  // --- A memory map ---------------------------------------------------------------------------

  // memoryMap({label, onSelect}).update(blocks): blocks side by side, each as wide as its bytes.
  // block: {name, bytes, swatch (a CSS colour, or null for empty), note, title}. With onSelect
  // the blocks are buttons; map.select(i) presses one.
  function memoryMap({ label, onSelect }) {
    const el = h("div", { class: "dsw-memmap", role: onSelect ? "group" : "img", "aria-label": label });
    let selected = -1, items = [];
    el.update = blocks => {
      el.textContent = "";
      items = blocks.map((b, i) => {
        const block = h(onSelect ? "button" : "div", {
          class: "dsw-block" + (b.swatch ? "" : " empty"), type: onSelect ? "button" : null,
          "--grow": b.bytes, "--swatch": b.swatch || "transparent", title: b.title,
          onclick: onSelect ? () => { el.select(i); onSelect(i); } : null },
          h("b", { text: b.name }), h("small", { text: size(b.bytes) }), b.note ? h("small", { text: b.note }) : null);
        return block;
      });
      el.append(...items);
      el.select(selected);
    };
    el.select = i => {
      selected = i;
      if (onSelect) items.forEach((b, j) => b.setAttribute("aria-pressed", String(i === j)));
    };
    return el;
  }

  // A legend: [{label, swatch (null: empty)}].
  function legend(entries) {
    return h("div", { class: "dsw-legend" }, entries.map(e =>
      h("span", {}, h("i", { class: e.swatch ? null : "empty", "--swatch": e.swatch || "transparent" }), e.label)));
  }

  // --- A pixel canvas ---------------------------------------------------------------------------

  // pixelCanvas({width, height, maxScale, draw}): a width x height canvas (DS pixels), shown at
  // the largest whole number of screen pixels per DS pixel that fits its container, so every DS
  // pixel is the same size and edges stay sharp. draw(ctx, canvas) paints it; canvas.redraw()
  // repaints (it also runs on resize and theme change). canvas.pixels() -> ImageData to fill
  // and canvas.put(imageData) to show it, for drawing pixel by pixel.
  function pixelCanvas({ width, height, maxScale = 4, draw, label }) {
    const canvas = h("canvas", { class: "dsw-pixels", width, height, role: "img", "aria-label": label });
    const ctx = canvas.getContext("2d");
    ctx.imageSmoothingEnabled = false;
    canvas.redraw = () => draw && draw(ctx, canvas);
    canvas.pixels = () => ctx.createImageData(width, height);
    canvas.put = img => ctx.putImageData(img, 0, 0);
    function fit() {
      const parent = canvas.parentElement;
      if (!parent) return;
      const ratio = window.devicePixelRatio || 1;
      const available = parent.clientWidth * ratio;
      const scale = Math.max(1, Math.min(maxScale * Math.ceil(ratio), Math.floor(available / width)));
      canvas.style.width = width * scale / ratio + "px";
      canvas.style.height = height * scale / ratio + "px";
    }
    new ResizeObserver(fit).observe(document.body);
    requestAnimationFrame(() => { fit(); canvas.redraw(); });
    onTheme(canvas.redraw);
    return canvas;
  }

  // --- Theme --------------------------------------------------------------------------------------

  function colour(el, name) { return getComputedStyle(el).getPropertyValue(name).trim(); }

  const themeListeners = [];
  function onTheme(fn) { themeListeners.push(fn); }
  function themeChanged() { for (const fn of themeListeners) fn(); }
  new MutationObserver(themeChanged).observe(document.body || document.documentElement,
    { attributes: true, attributeFilter: ["data-theme"] });
  matchMedia("(prefers-color-scheme: dark)").addEventListener("change", themeChanged);

  window.dsw = { define, h, size, choice, slider, toggle, counter, memoryMap, legend, pixelCanvas, colour, onTheme };

  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", mountAll);
  else mountAll();
})();
