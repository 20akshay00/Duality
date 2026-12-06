// Fixed point (onboarding chapter 1). The reader types a number; the widget shows what fx12 (or
// fx8) stores: the 32-bit integer round(x * 2^F), the value it stands for, and the error, with
// a number line of the steps around it. As duality/core/math/scalar/fixed.h: a decimal in the code
// is rounded to the nearest step; the integer must fit 32 bits. A second line adds the number
// to itself n times, to show that an error repeats with each addition.
//
//     <div data-widget="fixed-point" data-value="0.1"></div>

(function () {
  "use strict";
  const INT_MAX = 2 ** 31 - 1, INT_MIN = -(2 ** 31);

  dsw.define("fixed-point", (host, options) => {
    const { h } = dsw;
    let text = options.value || "0.1", bits = 12, times = 10;

    const input = h("input", { type: "text", value: text, inputmode: "decimal", size: 14,
      "aria-label": "A number", class: "dsw-fx-input" });
    input.addEventListener("input", () => { text = input.value; update(); });
    const format = dsw.choice({ label: "Type", value: "12", options: [
      { value: "12", label: "fx12 (12 bits after the point)" }, { value: "8", label: "fx8 (8 bits)" }],
      onChange: v => { bits = Number(v); update(); } });
    const facts = h("div", { class: "dsw-card dsw-fx-facts" });
    const sum = h("p", { class: "dsw-small", "aria-live": "polite" });
    const repeat = dsw.slider({ label: "Add it up", min: 2, max: 1000, value: times,
      format: v => v + " times", onInput: v => { times = v; update(); } });

    const canvas = h("canvas", { role: "img", "aria-label": "The steps of the fixed-point type around the number" });
    const ctx = canvas.getContext("2d");
    const HEIGHT = 64;
    let stored = null, value = null;

    // Exact decimal of n / 2^bits (always finite: 2^bits divides a power of ten).
    function exact(n) {
      const negative = n < 0, a = Math.abs(n), scale = 2 ** bits;
      const whole = Math.floor(a / scale);
      let frac = a - whole * scale, digits = "";
      while (frac !== 0) { frac *= 10; digits += Math.floor(frac / scale); frac %= scale; }
      return (negative ? "-" : "") + whole + (digits ? "." + digits : "");
    }
    const short = v => Number(v.toPrecision(6)).toString();

    function draw() {
      const ratio = window.devicePixelRatio || 1;
      const width = Math.max(280, canvas.parentElement ? canvas.parentElement.clientWidth : 500);
      canvas.width = Math.round(width * ratio); canvas.height = Math.round(HEIGHT * ratio);
      canvas.style.width = width + "px"; canvas.style.height = HEIGHT + "px";
      ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
      ctx.clearRect(0, 0, width, HEIGHT);
      if (stored === null) return;
      const c = name => dsw.colour(host, name);
      ctx.font = "12px " + getComputedStyle(host).fontFamily;
      ctx.textAlign = "center";
      // Steps stored-4 .. stored+4 across the width.
      const SPAN = 4, step = 1 / 2 ** bits;
      const x = v => width / 2 + (v - stored * step) / step * (width - 40) / (2 * SPAN);
      const axisY = 30;
      ctx.fillStyle = c("--dsw-line");
      ctx.fillRect(10, axisY, width - 20, 1);
      for (let k = -SPAN; k <= SPAN; k++) {
        const xx = x((stored + k) * step);
        const here = k === 0;
        ctx.fillStyle = here ? c("--dsw-accent") : c("--dsw-muted");
        ctx.fillRect(xx - (here ? 1.5 : 0.5), axisY - (here ? 10 : 6), here ? 3 : 1, here ? 20 : 12);
        ctx.fillStyle = here ? c("--dsw-ink") : c("--dsw-muted");
        if (k % 2 === 0 || here) ctx.fillText(String(stored + k), xx, axisY + 22);
      }
      // The typed number.
      const vx = x(value);
      ctx.fillStyle = c("--dsw-series-2");
      ctx.beginPath(); ctx.moveTo(vx, axisY - 4); ctx.lineTo(vx - 5, axisY - 13); ctx.lineTo(vx + 5, axisY - 13); ctx.fill();
      ctx.fillStyle = c("--dsw-ink");
      ctx.fillText("you typed " + short(value), Math.min(Math.max(vx, 60), width - 60), 9);
    }

    function row(name, val) { return h("div", {}, h("span", { class: "dsw-fx-name", text: name }), h("code", { text: val })); }

    function update() {
      facts.textContent = "";
      const v = Number(text.trim());
      if (text.trim() === "" || !Number.isFinite(v)) {
        stored = null;
        facts.append(h("span", { class: "dsw-no", text: "Not a number." }));
        sum.textContent = ""; draw(); return;
      }
      const scale = 2 ** bits, n = Math.round(v * scale);
      if (n > INT_MAX || n < INT_MIN) {
        stored = null;
        facts.append(h("span", { class: "dsw-no",
          text: "That's too large. An fx" + bits + " holds about -" + (2 ** (31 - bits)).toLocaleString("en-US") +
                " to +" + (2 ** (31 - bits)).toLocaleString("en-US") + "." }));
        sum.textContent = ""; draw(); return;
      }
      stored = n; value = v;
      const err = n / scale - v;
      facts.append(
        row("Stored integer", n.toLocaleString("en-US") + "  (" + short(v) + " x " + scale + ", rounded)"),
        row("Stands for", exact(n)),
        row("Error", err === 0 ? "none, it's exact" : (err > 0 ? "+" : "") + err.toPrecision(3)),
        row("Step", "1/" + scale + " = " + short(1 / scale)));
      const total = n * times, exactTotal = v * times;
      sum.textContent = total / scale === exactTotal
        ? "Added up " + times + " times, it gives exactly " + short(exactTotal) + "."
        : "Added up " + times + " times, it gives " + short(total / scale) + " instead of " + short(exactTotal) +
          ". The small error comes back with every addition, so it grows to " +
          Math.abs(total / scale - exactTotal).toPrecision(3) + ".";
      draw();
    }

    host.append(h("p", { class: "dsw-title", text: "How a fixed-point type stores a number" }),
      h("div", { class: "dsw-row" }, h("label", { class: "dsw-slider" }, h("span", { text: "Number" }), input), format),
      h("div", { class: "dsw-section" }, canvas), facts,
      h("div", { class: "dsw-section" }, repeat, sum));
    new ResizeObserver(draw).observe(host);
    dsw.onTheme(draw);
    update();
  });
})();
