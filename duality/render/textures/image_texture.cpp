#include "duality/render/textures/image_texture.h"

#include "duality/core/assert.h"

#include <cstring>

namespace {
// An image texture's data: one 4bpp frame of 15 colours, the storage the caller's.
TextureData imageData(int width, int height, const uint8_t *tiles, const uint16_t *palette)
{
    static const uint16_t oneFrameTicks = 1;
    TextureData d{};
    d.format = SpriteFormat::Bpp4;
    d.width = uint16_t(width);
    d.height = uint16_t(height);
    d.colourCount = 15;
    d.frameCount = 1;
    d.palette = palette + 1; // entry 1 first; entry 0 is transparent
    d.tiles = tiles;
    d.frameTicks = &oneFrameTicks;
    return d;
}
} // namespace

ImageTexture::ImageTexture(const char *name, int width, int height, uint8_t *tiles, uint16_t *palette)
    : width_(width), height_(height), tiles_(tiles), palette_(palette),
      data_(imageData(width, height, tiles, palette)), texture_(Texture::image(name, data_))
{
    DL_ASSERT(Texture::isLegalSize(width, height), "image texture '%s': %dx%d is not a hardware sprite size", name,
              width, height);
}

void ImageTexture::set(const uint8_t *tiles, const uint16_t *palette)
{
    std::memcpy(tiles_, tiles, size_t(width_) * size_t(height_) / 2);
    std::memcpy(palette_, palette, 16 * sizeof(uint16_t));
    texture_.imageChanged();
}

void ImageTexture::clear()
{
    std::memset(tiles_, 0, size_t(width_) * size_t(height_) / 2);
    texture_.imageChanged();
}
