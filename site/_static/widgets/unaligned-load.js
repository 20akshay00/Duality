// A 32-bit number read from an address that isn't a multiple of 4 (onboarding chapter 10): the PC
// reads the four bytes that are there; the ARM9 reads the word at the address rounded down and
// rotates it right by 8 bits per byte of misalignment (GBATEK, "ARM CPU Memory Alignments",
// mis-aligned LDR). The number is an enemy's x in a level file, so the DS places it elsewhere.
//
//     <div data-widget="unaligned-load"></div>

(function () {
  "use strict";
  const X = 100, Y = 72;             // the enemy's place, as the file says
  const hex = (v, digits) => v.toString(16).toUpperCase().padStart(digits, "0");

  dsw.define("unaligned-load", host => {
    const { h } = dsw;
    let offset = 1;

    // The file in memory from address 0x1000: a type byte at offset - 1 (when there's room), x as
    // four bytes from `offset`, then filler. Little-endian, as on both machines.
    function bytesFor(off) {
      const b = new Array(12).fill(0xEE);
      if (off > 0) b[off - 1] = 0x03;
      for (let i = 0; i < 4; i++) b[off + i] = (X >>> (8 * i)) & 0xFF;
      return b;
    }
    const word = (b, at) => (b[at] | b[at + 1] << 8 | b[at + 2] << 16 | b[at + 3] << 24) >>> 0;
    const rotateRight = (v, bits) => bits ? ((v >>> bits) | (v << (32 - bits))) >>> 0 : v;

    const cells = h("div", { class: "dsw-ul-bytes", role: "img" });
    const pcLine = h("p", { class: "dsw-small", "aria-live": "off" });
    const dsLine = h("p", { class: "dsw-small", "aria-live": "off" });
    const note = h("p", { class: "dsw-sm-message", "aria-live": "polite" });
    let pcX = X, dsX = X;

    function screen(label, getX) {
      const canvas = dsw.pixelCanvas({ width: 128, height: 96, maxScale: 2, label,
        draw: ctx => {
          ctx.fillStyle = dsw.colour(host, "--dsw-surface"); ctx.fillRect(0, 0, 128, 96);
          ctx.fillStyle = dsw.colour(host, "--dsw-series-2"); ctx.fillRect(0, 84, 128, 12);   // the ground
          const x = getX() / 2;
          if (x >= -8 && x < 128) { ctx.fillStyle = dsw.colour(host, "--dsw-series-4"); ctx.fillRect(Math.round(x), Y / 2 + 4, 8, 8); }
        } });
      return { el: h("figure", {}, canvas, h("figcaption", { class: "dsw-small", text: label })), canvas };
    }
    const pcScreen = screen("On the PC", () => pcX);
    const dsScreen = screen("On the DS", () => dsX);

    function draw() {
      const b = bytesFor(offset), address = 0x1000 + offset;
      pcX = word(b, offset) | 0;
      const aligned = offset & ~3;
      dsX = rotateRight(word(b, aligned), 8 * (offset & 3)) | 0;
      cells.textContent = "";
      cells.setAttribute("aria-label", "Twelve bytes from address 1000 hexadecimal");
      b.forEach((v, i) => {
        const cls = ["dsw-ul-byte"];
        if (i >= offset && i < offset + 4) cls.push("pc");
        if (i >= aligned && i < aligned + 4) cls.push("ds");
        cells.append(h("span", { class: cls.join(" ") }, h("small", { text: hex(0x1000 + i, 4) }), h("b", { text: hex(v, 2) })));
      });
      pcLine.textContent = "The PC reads the 4 bytes at " + hex(address, 4) + ": x = " + pcX + ".";
      dsLine.textContent = offset & 3
        ? "The ARM9 reads the 4 bytes at " + hex(0x1000 + aligned, 4) + " and turns them " + (offset & 3) + " byte" +
          ((offset & 3) > 1 ? "s" : "") + " to the right: x = " + dsX + "."
        : "The ARM9 reads the same 4 bytes: x = " + dsX + ".";
      note.textContent = pcX === dsX ? "Both agree, because the address is a multiple of 4." :
        "The enemy is at x = " + dsX + " on the DS, far off the screen, and nothing warned you.";
      pcScreen.canvas.redraw(); dsScreen.canvas.redraw();
    }

    const pick = dsw.choice({ label: "x starts at byte", value: offset,
      options: [0, 1, 2, 3].map(n => ({ value: n, label: "1000 + " + n })),
      onChange: v => { offset = Number(v); draw(); } });

    host.append(h("p", { class: "dsw-title", text: "Reading x from a level file" }),
      h("div", { class: "dsw-row" }, h("span", { text: "x starts at address" }), pick), cells, pcLine, dsLine,
      h("div", { class: "dsw-ul-screens" }, pcScreen.el, dsScreen.el), note,
      dsw.legend([{ label: "the bytes the PC reads", swatch: "var(--dsw-series-1)" },
        { label: "the bytes the ARM9 reads", swatch: "var(--dsw-series-3)" }]));
    draw();
  });
})();
