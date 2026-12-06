// CanvasTexture: a picture drawn at run time, shown by a Background2D on a Bitmap layer (the
// screen plan, docs/learning/screen-plan.html): painting with the stylus, a map revealed as you go,
// trails, a graph. It is a texture like any other: a Background2D names it, on either screen
// or both, and it turns and scales with its node (or a PerspectiveEffect lays it flat).
//
//     CanvasTextureOf<256, 192> paint("paint");     // a global: the storage is in it (48 KB)
//     paint.circle(x, y, 3, Color::rgb(31, 8, 8));   // in a node's process()
//     { "type": "Background2D", "props": { "texture": "paint", "layer": "Paint" } }
//
// Its pixels are bitmap palette entries (render/textures/bitmap_palette.h): every bitmap on both
// screens shares 224 colours; a colour the canvas draws with takes one the first time (past
// 224, it draws transparent). clear() gives them back. Only the rows drawn on are copied to
// VRAM, once per frame. Costs the CPU per pixel drawn: fine for strokes and shapes, not
// for redrawing the whole canvas every frame.

#pragma once

#include "duality/core/color.h"
#include "duality/render/textures/texture.h"

#include <cstdint>

class CanvasTexture
{
public:
    // `pixels`: width x height bytes (at most 256 x 256), kept by the caller (CanvasTextureOf).
    CanvasTexture(const char *name, int width, int height, uint8_t *pixels);
    ~CanvasTexture();
    CanvasTexture(const CanvasTexture &) = delete;
    CanvasTexture &operator=(const CanvasTexture &) = delete;

    Texture &texture() { return texture_; }
    int width() const { return width_; }
    int height() const { return height_; }

    // Everything transparent, its colours given back.
    void clear();
    // A pixel; alpha 0 erases (transparent). Outside the canvas: nothing.
    void set(int x, int y, Color color);
    Color get(int x, int y) const; // alpha 0 where transparent
    void fill(int x, int y, int w, int h, Color color);
    // A line `thickness` pixels wide (round ends), from (x0, y0) to (x1, y1).
    void line(int x0, int y0, int x1, int y1, Color color, int thickness = 1);
    void circle(int cx, int cy, int radius, Color color, bool filled = true);

private:
    uint8_t entryFor(Color color); // 0: transparent (or no entry left)
    void span(int x0, int x1, int y, uint8_t entry); // pixels x0 <= x < x1 on row y, clipped

    int width_, height_;
    uint8_t *pixels_;
    Texture texture_;
    bool held_[256] = {}; // bitmap palette entries this canvas has taken
};

// A canvas with its pixels inside it (a global, or in scene memory with its node).
template <int W, int H>
struct CanvasStorage
{
    static_assert(W > 0 && H > 0 && W <= 256 && H <= 256, "a canvas is at most 256 x 256");
    uint8_t storage[W * H] = {};
};
template <int W, int H>
class CanvasTextureOf : private CanvasStorage<W, H>, public CanvasTexture
{
public:
    explicit CanvasTextureOf(const char *name) : CanvasTexture(name, W, H, this->storage) {}
};
