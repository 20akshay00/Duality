#include "duality/render/texture.h"

#include "duality/core/assert.h"
#include "duality/platform/platform.h"
#include "duality/render/sprite_palettes.h"

#include "duality/core/hash.h"

#include <cstring>

namespace {
// Scratch space for generating one texture (largest sprite: 64x64 at 8bpp).
uint8_t rowBuffer[64 * 64];
uint8_t tileBuffer[64 * 64];

// The list of all textures. constinit: valid before any texture's constructor runs.
constinit Texture *textureList = nullptr;
} // namespace

// --- The list of textures ----------------------------------------------------------

Texture::Texture(const char *name, int width, int height, TextureGenerator generate, const TextureData *data)
    : name_(name), id_(core::hashName(name)), width_(width), height_(height), generate_(generate), data_(data)
{
    next_ = textureList;
    textureList = this;
}

Texture::~Texture()
{
    // Unlink (textures are few, and almost always globals that live forever).
    for (Texture **link = &textureList; *link; link = &(*link)->next_)
        if (*link == this)
        {
            *link = next_;
            break;
        }
}

Texture *Texture::first() { return textureList; }

Texture *Texture::find(uint32_t id)
{
    for (Texture *t = textureList; t; t = t->next_)
        if (t->id_ == id)
            return t;
    return nullptr;
}

Texture *Texture::find(const char *name) { return find(core::hashName(name)); }

const TextureAnimation *Texture::findAnimation(const char *name) const
{
    for (int i = 0; i < animationCount(); i++)
        if (std::strcmp(data_->animations[i].name, name) == 0)
            return &data_->animations[i];
    return nullptr;
}

bool Texture::isLegalSize(int width, int height)
{
    switch ((width << 8) | height)
    {
    case (8 << 8) | 8:   case (16 << 8) | 16: case (32 << 8) | 32: case (64 << 8) | 64:
    case (16 << 8) | 8:  case (32 << 8) | 8:  case (32 << 8) | 16: case (64 << 8) | 32:
    case (8 << 8) | 16:  case (8 << 8) | 32:  case (16 << 8) | 32: case (32 << 8) | 64:
        return true;
    }
    return false;
}

void Texture::toTiles(const uint8_t *rows, uint8_t *tiles, int width, int height)
{
    int tilesPerRow = width / 8;
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
        {
            int tile = (y / 8) * tilesPerRow + (x / 8);
            tiles[tile * 64 + (y % 8) * 8 + (x % 8)] = rows[y * width + x];
        }
}

void Texture::acquire(Engine screen)
{
    int s = int(screen);
    if (users_[s]++ > 0)
        return; // already uploaded on this screen

    if (isBackground()) // distinct tiles into the image tile pool, the palette into an extended one
    {
        tiles_[s] = TileHandle{platform::uploadImageTiles(screen, data_->tiles, data_->tileCount)};
        paletteSlot_[s] = uint8_t(sprite_palettes::acquireBackground(screen, data_->palette, data_->colourCount));
        return;
    }

    DL_ASSERT(isLegalSize(width_, height_), "texture '%s': %dx%d is not a hardware sprite size",
              name_, width_, height_);

    if (data_) // imported: ready-made tiles, and a palette slot
    {
        tiles_[s] = platform::uploadTiles(screen, data_->tiles, width_, height_, data_->format, data_->frameCount);
        paletteSlot_[s] =
            uint8_t(sprite_palettes::acquire(screen, data_->format, data_->palette, data_->colourCount));
        return;
    }

    Canvas canvas{width_, height_, rowBuffer};
    for (int i = 0; i < width_ * height_; i++)
        rowBuffer[i] = 0; // start transparent
    generate_(canvas);

    toTiles(rowBuffer, tileBuffer, width_, height_);
    tiles_[s] = platform::uploadTiles(screen, tileBuffer, width_, height_, SpriteFormat::Bpp8, 1);
    paletteSlot_[s] = sprite_palettes::SHARED_SLOT;
}

void Texture::release(Engine screen)
{
    int s = int(screen);
    DL_ASSERT(users_[s] > 0, "texture '%s': released more often than acquired", name_);
    if (--users_[s] > 0)
        return;
    if (isBackground())
    {
        platform::freeImageTiles(screen, tiles_[s].value);
        sprite_palettes::releaseBackground(screen, paletteSlot_[s]);
        tiles_[s] = TileHandle{};
        return;
    }
    platform::freeTiles(screen, tiles_[s]);
    tiles_[s] = TileHandle{};
    if (data_)
        sprite_palettes::release(screen, data_->format, paletteSlot_[s]);
}
