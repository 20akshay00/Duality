#include "duality/render/2d/bitmap_sprites.h"

#include "duality/platform/platform.h"
#include "duality/render/textures/screen_plan_change.h"
#include "duality/render/textures/sprite_palettes.h"
#include "duality/render/textures/texture.h"

#include <algorithm>

namespace {

// The largest sprite (64 x 64) as a bitmap, and as palette indices (a procedural frame).
alignas(4) uint8_t pixels[64 * 64 * 2];
uint8_t indices[64 * 64];

} // namespace

BitmapSprites::~BitmapSprites()
{
    for (int e = 0; e < ENGINE_COUNT; e++)
        if (recipeGeneration_[e] == screen_plan::recipeGeneration()) // else the runs went with the old recipe
            for (Copy &c : copies_[e])
                if (c.texture)
                    platform::freeTiles(Engine(e), c.tiles);
}

void BitmapSprites::begin(Engine engine)
{
    // A VRAM recipe change emptied the sprite memory: the runs are gone (nothing to free).
    const bool emptied = recipeGeneration_[int(engine)] != screen_plan::recipeGeneration();
    recipeGeneration_[int(engine)] = screen_plan::recipeGeneration();
    for (Copy &c : copies_[int(engine)])
    {
        if (emptied)
            c = Copy{};
        c.asked = false;
    }
}

TileHandle BitmapSprites::frameFor(Engine engine, const Texture &texture, int frame, Color tint)
{
    const uint16_t rgb = uint16_t(tint.value & 0x7FFF);
    Copy *list = copies_[int(engine)];
    for (int i = 0; i < COPIES; i++) // the same frame and tint: share it
        if (list[i].texture == &texture && list[i].version == texture.pixelsVersion() && list[i].frame == frame &&
            list[i].tint == rgb)
        {
            list[i].asked = true;
            return list[i].tiles;
        }
    for (int i = 0; i < COPIES; i++) // one of this texture nobody asked for yet (animating, or a tint tweened)
        if (list[i].texture == &texture && !list[i].asked)
        {
            // Into a new run, the old one freed after the frame: the screen still shows the old
            // run, and the pixels' buffer is shared, so it can't wait for VBlank (G11). Without
            // room, the copy keeps its old picture this frame and tries again next.
            const TileHandle tiles = platform::reserveSpriteBlocks(
                engine, spriteBlocks(texture.width(), texture.height(), SpriteFormat::Bitmap));
            list[i].asked = true;
            if (!tiles.valid())
                return list[i].tiles;
            platform::freeTiles(engine, list[i].tiles);
            list[i].tiles = tiles;
            remake(list[i], engine, frame, rgb);
            return list[i].tiles;
        }
    for (int i = 0; i < COPIES; i++)
    {
        Copy &c = list[i];
        if (c.texture)
            continue;
        const TileHandle tiles = platform::reserveSpriteBlocks(
            engine, spriteBlocks(texture.width(), texture.height(), SpriteFormat::Bitmap));
        if (!tiles.valid())
            return tiles; // sprite VRAM is full
        c.texture = &texture;
        c.tiles = tiles;
        remake(c, engine, frame, rgb);
        return tiles;
    }
    return TileHandle{};
}

void BitmapSprites::end(Engine engine)
{
    for (Copy &c : copies_[int(engine)])
        if (c.texture && !c.asked)
        {
            platform::freeTiles(engine, c.tiles);
            c = Copy{};
        }
}

int BitmapSprites::used(Engine engine) const
{
    int n = 0;
    for (const Copy &c : copies_[int(engine)])
        n += c.texture != nullptr;
    return n;
}

void BitmapSprites::remake(Copy &copy, Engine engine, int frame, uint16_t tint)
{
    copy.version = copy.texture->pixelsVersion();
    copy.frame = int16_t(frame);
    copy.tint = tint;
    copy.asked = true;
    makePixels(*copy.texture, frame, tint, pixels);
    platform::writeSpriteBlocks(engine, copy.tiles, pixels,
                                spriteBytes(copy.texture->width(), copy.texture->height(), SpriteFormat::Bitmap));
}

// Row by row: rgb15 (tinted) with bit 15 set where the index isn't 0. The texture's
// pixels are in tile order (8x8 tiles, row-major); imported ones are its data's frame,
// procedural ones are drawn again (they aren't kept).
void BitmapSprites::makePixels(const Texture &texture, int frame, uint16_t tint, uint8_t *out)
{
    const int w = texture.width(), h = texture.height();
    const TextureData *data = texture.data();
    const Color t(tint);
    const uint8_t *tiles = nullptr;
    const bool four = texture.format() == SpriteFormat::Bpp4;
    if (data)
        tiles = data->tiles + size_t(frame) * size_t(spriteBytes(w, h, texture.format()));
    else
    {
        Canvas canvas{w, h, indices};
        std::fill(indices, indices + w * h, uint8_t(0));
        if (texture.generator())
            texture.generator()(canvas);
    }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
        {
            int index;
            if (!data)
                index = indices[y * w + x];
            else
            {
                const int tile = (y / 8) * (w / 8) + x / 8, inTile = (y % 8) * 8 + x % 8;
                index = four ? (inTile % 2 ? tiles[tile * 32 + inTile / 2] >> 4 : tiles[tile * 32 + inTile / 2] & 15)
                             : tiles[tile * 64 + inTile];
            }
            uint16_t p = 0;
            if (index) // imported palettes start at entry 1; the shared one is all 256 entries
                p = uint16_t(0x8000 | t.tint(data ? data->palette[index - 1] : sprite_palettes::shared[index]));
            out[(y * w + x) * 2] = uint8_t(p);
            out[(y * w + x) * 2 + 1] = uint8_t(p >> 8);
        }
}
