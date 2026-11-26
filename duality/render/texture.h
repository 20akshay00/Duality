// Texture: an image, uploaded to VRAM while nodes use it: a sprite image
// (Sprite2D), or a background image (Background2D, on an image layer).
//
// A texture is declared once (typically as a global) with a name, a size and
// a pixel source. Its pixels are produced and uploaded to a screen's sprite
// VRAM when the first sprite using it on that screen enters the scene tree,
// and freed when the last one leaves: reference counting per screen.
//
// Textures are made by named constructors, one per pixel source:
//
//   procedural   a generator function draws 8bpp palette indices (0 = transparent)
//                into the shared sprite palette (render::setPalette):
//                    void drawArrow(Canvas &c) { ... c.set(x, y, colourIndex) ... }
//                    Texture arrow = Texture::procedural("arrow", 32, 32, drawArrow);
//   fromData     imported art (docs/art.html): the art converter turns the game's
//                art/ files into pixels, a palette of their own and frames, in a
//                generated art.cpp. Each texture is 4bpp or 8bpp, and takes a
//                palette slot (render/sprite_palettes.h) on each screen it's shown on.
//
// Sprite textures have legal hardware sprite sizes: 8x8, 16x16, 32x32, 64x64,
// 16x8, 32x8, 32x16, 64x32, 8x16, 8x32, 16x32, 32x64. Art larger than 64x64 becomes
// a background texture (step 6c): any size, 8bpp, its distinct 8x8 tiles once
// each plus a map saying which tile (and which flip) goes in each cell. Those
// tiles go into the screen's image tile pool, the palette into an extended
// background palette.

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

// The order an animation plays its frames in (Aseprite's tag directions).
enum class AnimationDirection : uint8_t
{
    Forward,
    Reverse,
    PingPong, // forward, then back, without repeating the end frames
};

// A named run of a texture's frames (docs/art.html, section 6).
struct TextureAnimation
{
    const char *name;
    uint16_t first, count;
    AnimationDirection direction;
};

enum class TextureKind : uint8_t
{
    Sprite,
    Background, // for Background2D (image layers)
};

// Pixels and palette made at build time (the art converter writes these into art.cpp).
struct TextureData
{
    SpriteFormat format;
    uint16_t width, height; // sprite: the hardware sprite size; background: the image's size
    uint8_t colourCount;   // palette entries 1..colourCount
    uint16_t frameCount;
    const uint16_t *palette;    // colourCount rgb15 colours, entry 1 first
    const uint8_t *tiles;       // frameCount images, one after another, in tile order
    const uint16_t *frameTicks; // how long each frame is shown, in frames (60 per second)
    uint16_t animationCount;
    const TextureAnimation *animations;
    // Backgrounds only: `tiles` holds tileCount distinct 8bpp tiles, and `map` one
    // entry per 8x8 cell (ceil(width / 8) per row, row by row):
    //     bits 0-9 tile number, 1-based (0: an empty cell), bit 10 flip x, bit 11 flip y.
    TextureKind kind = TextureKind::Sprite;
    uint16_t tileCount = 0;
    const uint16_t *map = nullptr;
};

class Texture
{
public:
    // Pixels drawn by a generator function when the texture is first uploaded.
    static Texture procedural(const char *name, int width, int height, TextureGenerator generate)
    {
        return Texture(name, width, height, generate, nullptr);
    }

    // Imported art (art.cpp). `data` must outlive the texture (it's a constant).
    static Texture fromData(const char *name, const TextureData &data)
    {
        return Texture(name, data.width, data.height, nullptr, &data);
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
    SpriteFormat format() const { return data_ ? data_->format : SpriteFormat::Bpp8; }
    int frameCount() const { return data_ ? data_->frameCount : 1; }
    int frameTicks(int frame) const { return data_ ? data_->frameTicks[frame] : 1; }
    int animationCount() const { return data_ ? data_->animationCount : 0; }
    const TextureAnimation &animation(int i) const { return data_->animations[i]; }
    const TextureAnimation *findAnimation(const char *name) const; // nullptr if it has none of that name
    const TextureData *data() const { return data_; } // nullptr: procedural
    TextureGenerator generator() const { return generate_; } // procedural: what draws it (tools draw it too)
    bool isBackground() const { return data_ && data_->kind == TextureKind::Background; }

    // Reference counting per screen (called by Sprite2D and Background2D as they
    // enter/leave the tree).
    void acquire(Screen screen); // first user on a screen: generate + upload
    void release(Screen screen); // last user gone: free the VRAM

    int users(Screen screen) const { return users_[int(screen)]; }
    // Where frame `frame` is in this screen's sprite VRAM (invalid if not uploaded there).
    // For a background: its first tile in the screen's image tile pool.
    TileHandle tiles(Screen screen, int frame = 0) const
    {
        const TileHandle t = tiles_[int(screen)];
        return t.valid() ? TileHandle{t.value + frame * spriteBlocks(width_, height_, format())} : t;
    }
    // The palette slot it uses on that screen (render/sprite_palettes.h): for a
    // procedural texture always 0, the shared palette. For a background: its
    // extended background palette.
    int paletteSlot(Screen screen) const { return paletteSlot_[int(screen)]; }

    static bool isLegalSize(int width, int height);

    // Rearrange row-by-row pixels into the hardware's tile order: 8x8 tiles,
    // left to right and top to bottom, each tile's 64 pixels row by row.
    static void toTiles(const uint8_t *rows, uint8_t *tiles, int width, int height);

private:
    // Private: callers say which pixel source they mean via a named constructor.
    // Joins the list of textures (texture.cpp).
    Texture(const char *name, int width, int height, TextureGenerator generate, const TextureData *data);

    const char *name_;
    uint32_t id_;
    Texture *next_ = nullptr;
    int width_, height_;
    TextureGenerator generate_;
    const TextureData *data_;
    uint16_t users_[SCREEN_COUNT] = {0, 0};
    uint8_t paletteSlot_[SCREEN_COUNT] = {0, 0};
    TileHandle tiles_[SCREEN_COUNT];
};
