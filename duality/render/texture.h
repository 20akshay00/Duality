// Texture: a procedurally generated sprite image.
//
// A texture is declared once (typically as a global) with a size and a
// generator function. Its pixels are generated and uploaded to a screen's
// sprite VRAM when the first sprite using it on that screen enters the scene
// tree, and freed when the last one leaves: reference counting per screen.
//
//     void drawArrow(Canvas &c) { ... c.set(x, y, colourIndex) ... }
//     Texture arrow{"arrow", 32, 32, drawArrow};
//     sprite.setTexture(&arrow);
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
    constexpr Texture(const char *name, int width, int height, TextureGenerator generate)
        : name_(name), width_(width), height_(height), generate_(generate) {}

    Texture(const Texture &) = delete; // reference counts must not be duplicated
    Texture &operator=(const Texture &) = delete;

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
    const char *name_;
    int width_, height_;
    TextureGenerator generate_;
    uint16_t users_[SCREEN_COUNT] = {0, 0};
    TileHandle tiles_[SCREEN_COUNT];
};
