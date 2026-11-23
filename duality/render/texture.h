// Texture: a sprite image, uploaded to VRAM while sprites use it.
//
// A texture is declared once (typically as a global) with a name, a size and
// a pixel source. Its pixels are produced and uploaded to a screen's sprite
// VRAM when the first sprite using it on that screen enters the scene tree,
// and freed when the last one leaves: reference counting per screen.
//
// Textures are made by named constructors, one per pixel source:
//
//     void drawArrow(Canvas &c) { ... c.set(x, y, colourIndex) ... }
//     Texture arrow = Texture::procedural("arrow", 32, 32, drawArrow);
//     sprite.setTexture(&arrow);
//
// Today the only source is procedural (a generator function). Imported art
// (e.g. Aseprite, converted at build time to pre-tiled pixels) will be a
// second named constructor, Texture::fromData(...); see the roadmap.
//
// Pixels are 8bpp palette indices (index 0 = transparent) into the shared
// sprite palette (render::setPalette). Sizes must be legal hardware sprite
// sizes: 8x8, 16x16, 32x32, 64x64, 16x8, 32x8, 32x16, 64x32, 8x16, 8x32,
// 16x32, 32x64.

#pragma once

#include "duality/platform/display_state.h"

#include <cstdint>

// What a generator draws into: width x height palette indices, row by row.
struct Canvas
{
    int width, height;
    uint8_t *pixels;

    void set(int x, int y, uint8_t index) { pixels[y * width + x] = index; }
    uint8_t get(int x, int y) const { return pixels[y * width + x]; }
};

using TextureGenerator = void (*)(Canvas &canvas);

class Texture
{
public:
    // Pixels drawn by a generator function when the texture is first uploaded.
    static Texture procedural(const char *name, int width, int height, TextureGenerator generate)
    {
        return Texture(name, width, height, generate);
    }

    Texture(const Texture &) = delete; // reference counts must not be duplicated
    Texture &operator=(const Texture &) = delete;
    ~Texture(); // leaves the list of textures

    // Every texture in the program, by name: scene files name textures, and
    // the loader looks them up here. (registry::verify() checks for duplicates.)
    static Texture *find(uint32_t id); // core::hashName(name); nullptr if unknown
    static Texture *find(const char *name);
    static Texture *first();           // walk with next(); the order is unspecified
    Texture *next() const { return next_; }
    uint32_t id() const { return id_; }

    const char *name() const { return name_; }
    int width() const { return width_; }
    int height() const { return height_; }

    // Reference counting per screen (called by Sprite2D as it enters/leaves the tree).
    void acquire(Screen screen); // first user on a screen: generate + upload
    void release(Screen screen); // last user gone: free the VRAM

    int users(Screen screen) const { return users_[int(screen)]; }
    TileHandle tiles(Screen screen) const { return tiles_[int(screen)]; }

    static bool isLegalSize(int width, int height);

    // Rearrange row-by-row pixels into the hardware's tile order: 8x8 tiles,
    // left to right and top to bottom, each tile's 64 pixels row by row.
    static void toTiles(const uint8_t *rows, uint8_t *tiles, int width, int height);

private:
    // Private: callers say which pixel source they mean via a named constructor.
    // Joins the list of textures (texture.cpp).
    Texture(const char *name, int width, int height, TextureGenerator generate);

    const char *name_;
    uint32_t id_;
    Texture *next_ = nullptr;
    int width_, height_;
    TextureGenerator generate_;
    uint16_t users_[SCREEN_COUNT] = {0, 0};
    TileHandle tiles_[SCREEN_COUNT];
};
