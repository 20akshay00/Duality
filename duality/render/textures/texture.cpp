#include "duality/render/textures/texture.h"

#include "duality/core/assert.h"
#include "duality/core/memory/block_allocator.h"
#include "duality/platform/platform.h"
#include "duality/render/textures/bitmap_palette.h"
#include "duality/render/textures/screen_plan_change.h"
#include "duality/render/textures/sprite_palettes.h"

#include "duality/core/hash.h"

#include <cstring>

namespace {
// Scratch space for generating one texture (largest sprite: 64x64 at 8bpp).
uint8_t rowBuffer[64 * 64];
uint8_t tileBuffer[64 * 64];

// Imported bitmaps' pixels as bitmap palette entries (Texture::acquireBitmap), in the game's BitmapMemory.
// constinit: that is handed over while the program starts, maybe before this file's constructors.
constinit uint8_t *bitmapMemory = nullptr;
constinit BlockAllocator<BitmapMemory::MOST_BYTES / BitmapMemory::BLOCK> bitmapBlocks;

// The list of all textures. constinit: valid before any texture's constructor runs.
constinit Texture *textureList = nullptr;
constinit uint32_t pixelsVersions = 0; // the last one given (Texture::pixelsVersion)
} // namespace

BitmapMemory::BitmapMemory(uint8_t *memory, int bytes)
{
    DL_ASSERT(bytes > 0 && bytes <= MOST_BYTES && bytes % BLOCK == 0, "BitmapMemory: %d bytes", bytes);
    bitmapMemory = memory;
    bitmapBlocks.setLimit(bytes / BLOCK);
}

// --- The list of textures ----------------------------------------------------------

Texture::Texture(const char *name, int width, int height, TextureGenerator generate, const TextureData *data)
    : name_(name), id_(core::hashName(name)), width_(width), height_(height), generate_(generate), data_(data)
{
    next_ = textureList;
    textureList = this;
    pixelsVersion_ = ++pixelsVersions;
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
    DL_ASSERT(has2D(), "texture '%s' was imported for 3D only (its import settings: \"use\": \"3d\"); "
                       "use \"both\" to show it in 2D too", name_);
    if (directColor_) // in RAM; the platform copies what is shown
    {
        users_[s]++;
        return;
    }
    if (isBitmap()) // one copy for both screens (the bitmap palette is the same on both)
    {
        if (users_[0] + users_[1] == 0)
            acquireBitmap();
        users_[s]++;
        return;
    }
    if (users_[s]++ > 0)
        return; // already uploaded on this screen

    if (isBackground()) // distinct tiles into the image tile pool, the palette into an extended one
    {
        tiles_[s] = TileHandle{platform::uploadImageTiles(screen, data_->tiles, data_->tileCount)};
        paletteSlot_[s] = uint8_t(sprite_palettes::acquireBackground(screen, data_->palette, data_->colourCount,
                                                                     data_->cycles, data_->cycleCount));
        return;
    }

    DL_ASSERT(ninePatch() || isLegalSize(width_, height_), "texture '%s': %dx%d is not a hardware sprite size",
              name_, width_, height_);
    uploadSprite(screen);
    if (ownPalette_)
    {
        const int slot = sprite_palettes::acquireExclusive(screen, data_->format, data_->palette, data_->colourCount);
        DL_ASSERT(slot >= 0, "image texture '%s': no free %s sprite palette on the %s screen", name_,
                  data_->format == SpriteFormat::Bpp4 ? "4bpp" : "8bpp", screen == Engine::Main ? "main" : "sub");
        paletteSlot_[s] = uint8_t(slot);
    }
    else
        paletteSlot_[s] = data_ ? uint8_t(sprite_palettes::acquire(screen, data_->format, data_->palette,
                                                                   data_->colourCount, data_->cycles,
                                                                   data_->cycleCount))
                                : uint8_t(sprite_palettes::SHARED_SLOT);
    if (screen == Engine::Main && !ninePatch()) // a nine-patch's pieces are always hardware sprites
        acquireQuad(); // drawn as quads there when the renderer chooses (with 3D texture memory)
}

void Texture::acquireQuad()
{
    if (quadUsers_++ == 0)
        uploadQuad();
}

void Texture::releaseQuad()
{
    DL_ASSERT(quadUsers_ > 0, "texture '%s': its quad form released more often than acquired", name_);
    if (--quadUsers_ == 0)
        textures_3d::release(quad_);
}

// The quad form into 3D texture memory, if the recipe gives 3D any: the stored 3D form, else made
// from the 2D tiles (an imported texture's, or a procedural one's drawn now, in the shared palette).
void Texture::uploadQuad()
{
    textures_3d::release(quad_); // a stale one (a recipe change) is only forgotten
    if (textures_3d::memory().slotMask() == 0)
        return; // no 3D textures in this recipe: drawn through OAM
    if (const Texture3DData *stored = texture3D())
    {
        quad_ = textures_3d::upload(*stored, frameCount(), false);
        quadFrameBytes_ = stored->texelBytesPerFrame();
        return;
    }
    const bool bpp4 = format() == SpriteFormat::Bpp4;
    quadFrameBytes_ = bpp4 ? width_ * height_ / 2 : width_ * height_;
    if (data_)
    {
        quad_ = textures_3d::uploadSpriteTiles(data_->tiles, width_, height_, bpp4, data_->frameCount, data_->palette,
                                               data_->colourCount);
        return;
    }
    Canvas canvas{width_, height_, rowBuffer};
    for (int i = 0; i < width_ * height_; i++)
        rowBuffer[i] = 0;
    generate_(canvas);
    toTiles(rowBuffer, tileBuffer, width_, height_);
    quad_ = textures_3d::uploadSpriteTiles(tileBuffer, width_, height_, false, 1, nullptr, 0);
    quad_.paletteParameter = textures_3d::sharedPaletteParameter(); // kept in step with render::setPalette
}

// A sprite texture's tiles into the screen's sprite memory: an imported one's ready-made, a
// procedural one's drawn now.
void Texture::uploadSprite(Engine screen)
{
    const int s = int(screen);
    DL_ASSERT(format() != SpriteFormat::Bpp8 || screen_plan::vram().engines[s].spriteExtPalettes,
              "texture '%s': the VRAM recipe gives the %s engine no extended sprite palettes, so no 8bpp sprites "
              "(import it as 4bpp, or choose another recipe)",
              name_, screen == Engine::Main ? "main" : "sub");
    if (const NinePatchData *patch = ninePatch())
    {
        // Pieces of several sizes, each from a block of its own: uploaded as that many one-block
        // images (16x16 at 4bpp, 16x8 at 8bpp: 128 bytes each).
        const bool bpp4 = data_->format == SpriteFormat::Bpp4;
        tiles_[s] = platform::uploadTiles(screen, data_->tiles, 16, bpp4 ? 16 : 8, data_->format, patch->blocks);
        return;
    }
    if (data_)
    {
        tiles_[s] = platform::uploadTiles(screen, data_->tiles, width_, height_, data_->format, data_->frameCount);
        return;
    }
    Canvas canvas{width_, height_, rowBuffer};
    for (int i = 0; i < width_ * height_; i++)
        rowBuffer[i] = 0; // start transparent
    generate_(canvas);
    toTiles(rowBuffer, tileBuffer, width_, height_);
    tiles_[s] = platform::uploadTiles(screen, tileBuffer, width_, height_, SpriteFormat::Bpp8, 1);
}

void Texture::imageChanged()
{
    DL_ASSERT(ownPalette_, "texture '%s': only an image texture (Texture::image) changes after it's made", name_);
    for (int s = 0; s < ENGINE_COUNT; s++)
        if (users_[s] > 0)
            sprite_palettes::refresh(Engine(s), data_->format, paletteSlot_[s]);
    tilesChanged();
}

void Texture::setSize(int width, int height)
{
    DL_ASSERT(users_[0] + users_[1] == 0 && isLegalSize(width, height), "texture '%s': can't become %dx%d", name_, width,
              height);
    width_ = width;
    height_ = height;
    pixelsVersion_ = ++pixelsVersions;
}

void Texture::tilesChanged()
{
    pixelsVersion_ = ++pixelsVersions;
    const int bytes = spriteBytes(width_, height_, data_->format) * data_->frameCount;
    for (int s = 0; s < ENGINE_COUNT; s++)
        if (users_[s] > 0)
            platform::writeSpriteBlocks(Engine(s), tiles_[s], data_->tiles, bytes);
    if (quadUsers_ > 0)
        uploadQuad();
}

void Texture::reuploadSprites(Engine screen)
{
    const int s = int(screen);
    for (Texture *t = first(); t; t = t->next())
    {
        if (t->users_[s] > 0 && !t->isBackground() && !t->isBitmap() && !t->isDirectColor())
            t->uploadSprite(screen);
        if (screen == Engine::Main && t->quadUsers_ > 0)
            t->uploadQuad(); // the 3D texture memory was emptied too (or is new)
    }
}

// An imported bitmap's pixels become bitmap palette entries, in a copy (the colours first
// get entries, shared with other bitmaps). A canvas's pixels are entries already.
void Texture::acquireBitmap()
{
    bitmapVersion_++;
    changedTop_ = 0;
    changedBottom_ = int16_t(height_);
    if (canvas_)
        return;
    DL_ASSERT(width_ <= 256 && height_ <= 256, "bitmap '%s': %dx%d is larger than a bitmap layer (256x256)", name_,
              width_, height_);
    for (int i = 0; i < data_->colourCount; i++)
        entries_[i + 1] = bitmap_palette::acquire(data_->palette[i]);
    const int bytes = width_ * height_;
    DL_ASSERT(bitmapMemory, "bitmap '%s': no BitmapMemory (the generated art.cpp has it when there is such art)", name_);
    copyBlock_ = bitmapBlocks.allocate((bytes + BitmapMemory::BLOCK - 1) / BitmapMemory::BLOCK);
    DL_ASSERT(copyBlock_ >= 0, "bitmap '%s': no room for its pixels (bitmaps in use at once: up to 128 KB)", name_);
    bitmapPixels_ = bitmapMemory + copyBlock_ * BitmapMemory::BLOCK;
    for (int i = 0; i < bytes; i++)
        bitmapPixels_[i] = entries_[data_->tiles[i]];
}

void Texture::releaseBitmap()
{
    if (canvas_)
        return;
    for (int i = 0; i < data_->colourCount; i++)
        bitmap_palette::release(entries_[i + 1]);
    bitmapBlocks.free(copyBlock_);
    copyBlock_ = -1;
    bitmapPixels_ = nullptr;
}

Texture Texture::directColor(const char *name, int height)
{
    DL_ASSERT(height > 0 && height <= 192, "picture '%s': %d rows; a Camera layer has 192", name, height);
    return Texture(name, height, DirectColor{});
}

void Texture::showDirect(const uint16_t *pixels)
{
    directPixels_ = pixels;
    bitmapVersion_++;
    changedTop_ = 0;
    changedBottom_ = int16_t(height_);
}

void Texture::markDrawn(int top, int bottom)
{
    top = top < 0 ? 0 : top;
    bottom = bottom > height_ ? height_ : bottom;
    if (top >= bottom)
        return;
    if (drawnTop_ >= drawnBottom_)
    {
        drawnTop_ = int16_t(top);
        drawnBottom_ = int16_t(bottom);
        return;
    }
    drawnTop_ = int16_t(top < drawnTop_ ? top : drawnTop_);
    drawnBottom_ = int16_t(bottom > drawnBottom_ ? bottom : drawnBottom_);
}

void Texture::commitDrawn()
{
    if (drawnTop_ >= drawnBottom_)
        return;
    bitmapVersion_++;
    changedTop_ = drawnTop_;
    changedBottom_ = drawnBottom_;
    drawnTop_ = drawnBottom_ = 0;
}

void Texture::relayout(Engine screen)
{
    const int s = int(screen);
    for (Texture *t = first(); t; t = t->next())
        if (t->users_[s] > 0 && t->isBackground())
            t->tiles_[s] = TileHandle{platform::uploadImageTiles(screen, t->data_->tiles, t->data_->tileCount)};
}

void Texture::release(Engine screen)
{
    int s = int(screen);
    DL_ASSERT(users_[s] > 0, "texture '%s': released more often than acquired", name_);
    if (directColor_)
    {
        users_[s]--;
        return;
    }
    if (isBitmap())
    {
        users_[s]--;
        if (users_[0] + users_[1] == 0)
            releaseBitmap();
        return;
    }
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
    if (screen == Engine::Main && !ninePatch())
        releaseQuad();
}
