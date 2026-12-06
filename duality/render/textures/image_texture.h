// ImageTexture: a sprite image whose pixels and colours the game sets at run time (Godot's
// ImageTexture), for pictures that aren't known when the game is built: a game's icon read
// from its ROM's banner, a picture loaded from the card.
//
//     ImageTextureOf<32, 32> icon("slot_icon");    // a global: the storage is in it (528 bytes)
//     icon.set(banner.icon, banner.palette);       // the hardware's 4bpp tiles and 16 colours
//     { "type": "Sprite2D", "props": { "texture": "slot_icon" } }
//
// It is a 4bpp sprite texture like an imported one: a Sprite2D or TextureButton names it, on
// either screen or both. Its palette takes a slot of its own on each screen it's shown on (one of
// the 16 4bpp sprite palettes), so set() changes only this texture: its tiles are written again
// where they are in VRAM and its colours uploaded again, without the nodes showing it noticing.
// Its size is a hardware sprite size (render/textures/texture.h); one frame.

#pragma once

#include "duality/render/textures/texture.h"

#include <cstdint>

class ImageTexture
{
public:
    // `tiles` (width x height / 2 bytes) and `palette` (16 colours) are kept by the caller
    // (ImageTextureOf). It starts transparent.
    ImageTexture(const char *name, int width, int height, uint8_t *tiles, uint16_t *palette);
    ImageTexture(const ImageTexture &) = delete;
    ImageTexture &operator=(const ImageTexture &) = delete;

    Texture &texture() { return texture_; }
    int width() const { return width_; }
    int height() const { return height_; }

    // New pixels and colours, shown from the next frame wherever the texture is in use.
    // `tiles`: width x height / 2 bytes in the hardware's 4bpp tile order (8x8 tiles, left to
    // right and top to bottom; two pixels a byte, the left one in the low 4 bits), as a DS
    // ROM banner's icon is stored. `palette`: 16 rgb15 colours; colour 0 is transparent.
    void set(const uint8_t *tiles, const uint16_t *palette);
    // Every pixel transparent.
    void clear();

private:
    int width_, height_;
    uint8_t *tiles_;
    uint16_t *palette_; // 16 colours; the texture's palette is entries 1..15
    TextureData data_;
    Texture texture_;
};

// An image texture with its storage inside it (a global, or in scene memory with its node).
template <int W, int H>
struct ImageStorage
{
    static_assert(Texture::isLegalSize(W, H), "an image texture has a hardware sprite size");
    uint8_t tiles[W * H / 2] = {};
    uint16_t palette[16] = {};
};
template <int W, int H>
class ImageTextureOf : private ImageStorage<W, H>, public ImageTexture
{
public:
    explicit ImageTextureOf(const char *name) : ImageTexture(name, W, H, this->tiles, this->palette) {}
};
