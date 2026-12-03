---
orphan: true
---

# The widget kit

For people writing the course's chapters: how a page shows an interactive demonstration. Not
linked from the site's menus.

## Embedding a widget

One line of HTML in the Markdown page. The text inside shows only when JavaScript is off:

```html
<div data-widget="vram-banks" data-recipe="3D">This demonstration needs JavaScript.</div>
```

`data-widget` names the script in `site/_static/widgets/` (here `vram-banks.js`); the other
`data-` attributes are the widget's options. Every page loads `kit.js`, which loads each named
script once and starts every widget on the page.

## Writing a widget

A widget is one file, `site/_static/widgets/NAME.js`, that hands the kit a function:

```js
(function () {
  dsw.define("NAME", (host, options) => {
    const sprites = dsw.counter({ label: "Sprites", limit: 128 });
    host.append(dsw.slider({ label: "Count", min: 0, max: 160, value: 0, onInput: v => sprites.set(v) }), sprites);
  });
})();
```

`kit.js`'s header lists the parts; `kit-demo.js` uses each one. Colours come from `kit.css`
(`--dsw-series-1` to `-8`, `--dsw-bad`, `--dsw-good`, the theme's text and line colours), so a
widget follows the reader's light or dark choice; canvases read them with `dsw.colour` and redraw
through `dsw.onTheme`. Text keeps the text colour; a coloured mark beside it says which thing it
is, and a limit passed says so in words as well as in red.

## A box that doesn't change height

A widget's box must keep its height while the reader plays with it, so the page below never
jumps. The kit does most of this. It never lets a box get shorter (it keeps the tallest height
the box has had at the current width, and measures again when the width changes). `kit.css` also
gives every element marked `aria-live` room for three lines. So give text that changes
(captions, messages, results) an `aria-live` attribute, `"polite"` for text a screen reader
should announce and `"off"` for text that changes every frame. Things that appear and disappear
belong in space that's already reserved: hide them with `visibility`, not `display`.

## The parts

<div data-widget="kit-demo">This demonstration needs JavaScript.</div>

## The VRAM bank map

Chapter 3's demonstration. Click a bank and give it a use; the menu offers only the uses that
bank allows, and a choice the hardware can't do is refused with the reason.

<div data-widget="vram-banks" data-recipe="2D">This demonstration needs JavaScript.</div>
