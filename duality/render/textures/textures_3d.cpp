#include "duality/render/textures/textures_3d.h"

#include "duality/core/assert.h"
#include "duality/platform/three_d/gx_command.h"
#include "duality/platform/platform.h"
#include "duality/render/textures/screen_plan_change.h"
#include "duality/render/textures/sprite_palettes.h"

namespace {
TextureMemory books;
uint32_t booksGeneration = ~0u; // the recipe generation the books are for; ~0: not set up yet
} // namespace

bool UploadedTexture3D::current() const
{
    return valid() && recipeGeneration == screen_plan::recipeGeneration();
}

namespace textures_3d {

TextureMemory &memory()
{
    if (booksGeneration != screen_plan::recipeGeneration())
    {
        const VramAssignment &vram = screen_plan::vram();
        books.reset(vram.textureSlots, vram.texturePaletteBytes);
        booksGeneration = screen_plan::recipeGeneration();
    }
    return books;
}

UploadedTexture3D upload(const Texture3DData &data, int frames, bool repeat)
{
    TextureMemory &m = memory();
    DL_ASSERT(m.slotMask() != 0, "3D texture: the VRAM recipe gives 3D no texture memory (use the \"3D\" recipe)");
    UploadedTexture3D out;
    out.recipeGeneration = screen_plan::recipeGeneration();
    out.texels = m.allocateTexels(data.format, data.width, data.height, frames);
    DL_ASSERT(out.texels.valid(), "3D texture memory full: no room for %d frame%s of %dx%d (%d of %d KB taken)",
              frames, frames == 1 ? "" : "s", data.width, data.height, int(m.texelBytesTaken() / 1024),
              int(m.texelBytesMapped() / 1024));
    platform::writeTextureMemory(out.texels.texelOffset, data.texels, data.texelBytesPerFrame() * frames);
    if (data.blockIndices)
        platform::writeTextureMemory(out.texels.blockIndexOffset, data.blockIndices,
                                     data.blockIndexBytesPerFrame() * frames);
    const uint8_t format = uint8_t(data.format);
    if (data.paletteColours > 0)
    {
        out.paletteOffset = m.allocatePalette(data.format, data.paletteColours);
        DL_ASSERT(out.paletteOffset >= 0, "3D texture palette memory full: no room for %d colours (%d of %d bytes taken)",
                  int(data.paletteColours), int(m.paletteBytesTaken()), int(m.paletteBytes()));
        platform::writeTexturePalette(out.paletteOffset, data.palette, data.paletteColours);
        out.paletteParameter = gxPaletteBase(out.paletteOffset, format);
    }
    GxTextureImage image;
    image.offset = out.texels.texelOffset;
    image.width = data.width;
    image.height = data.height;
    image.format = format;
    image.repeatS = image.repeatT = repeat;
    image.colour0Transparent = data.colour0Transparent;
    out.imageParameter = gxTextureImage(image);
    return out;
}

uint32_t frameParameter(const UploadedTexture3D &texture, const Texture3DData &data, int frame)
{
    return frameParameter(texture, data.texelBytesPerFrame(), frame);
}

uint32_t frameParameter(const UploadedTexture3D &texture, int frameBytes, int frame)
{
    // The offset is bits 0-15, in 8-byte steps: frame n starts n frames' bytes further on.
    const uint32_t step = uint32_t(frameBytes >> 3) * uint32_t(frame);
    return (texture.imageParameter & ~0xFFFFu) | ((texture.imageParameter + step) & 0xFFFFu);
}

void untile(const uint8_t *tiles, int width, int height, bool bpp4, uint8_t *texels)
{
    const int tileBytes = bpp4 ? 32 : 64, rowBytes = bpp4 ? 4 : 8; // one tile's, one tile row's
    const int tilesWide = width / 8, lineBytes = bpp4 ? width / 2 : width;
    for (int ty = 0; ty < height / 8; ty++)
        for (int tx = 0; tx < tilesWide; tx++)
        {
            const uint8_t *tile = tiles + (ty * tilesWide + tx) * tileBytes;
            for (int row = 0; row < 8; row++)
                for (int b = 0; b < rowBytes; b++)
                    texels[(ty * 8 + row) * lineBytes + tx * rowBytes + b] = tile[row * rowBytes + b];
        }
}

UploadedTexture3D uploadSpriteTiles(const uint8_t *tiles, int width, int height, bool bpp4, int frames,
                                    const uint16_t *palette, int colours)
{
    TextureMemory &m = memory();
    DL_ASSERT(m.slotMask() != 0, "sprite as a 3D quad: the VRAM recipe gives 3D no texture memory");
    const TexelFormat format = bpp4 ? TexelFormat::Palette16 : TexelFormat::Palette256;
    UploadedTexture3D out;
    out.recipeGeneration = screen_plan::recipeGeneration();
    out.texels = m.allocateTexels(format, width, height, frames);
    DL_ASSERT(out.texels.valid(), "3D texture memory full: no room for a sprite's %d frame%s of %dx%d as quads "
              "(%d of %d KB taken)", frames, frames == 1 ? "" : "s", width, height, int(m.texelBytesTaken() / 1024),
              int(m.texelBytesMapped() / 1024));
    static uint8_t rows[64 * 64]; // one frame (the largest sprite, 8bpp)
    const int frameBytes = bpp4 ? width * height / 2 : width * height;
    for (int f = 0; f < frames; f++)
    {
        untile(tiles + f * frameBytes, width, height, bpp4, rows);
        platform::writeTextureMemory(out.texels.texelOffset + f * frameBytes, rows, frameBytes);
    }
    GxTextureImage image;
    image.offset = out.texels.texelOffset;
    image.width = width;
    image.height = height;
    image.format = uint8_t(format);
    image.repeatS = image.repeatT = false;
    image.colour0Transparent = true;
    out.imageParameter = gxTextureImage(image);
    if (!palette)
        return out;
    // The palette with its transparent entry 0 in front; a 4bpp one is 16 entries.
    const int entries = bpp4 ? 16 : colours + 1;
    static uint16_t colourBuffer[256];
    for (int i = 0; i < entries; i++)
        colourBuffer[i] = i >= 1 && i <= colours ? palette[i - 1] : 0;
    out.paletteOffset = m.allocatePalette(format, entries);
    DL_ASSERT(out.paletteOffset >= 0, "3D texture palette memory full: no room for a sprite's %d colours "
              "(%d of %d bytes taken)", entries, int(m.paletteBytesTaken()), int(m.paletteBytes()));
    platform::writeTexturePalette(out.paletteOffset, colourBuffer, entries);
    out.paletteParameter = gxPaletteBase(out.paletteOffset, uint8_t(format));
    return out;
}

namespace {
int32_t sharedOffset = -1;           // the shared palette's 3D copy, in palette memory
uint32_t sharedGeneration = ~0u;     // the recipe it was allocated in
void writeShared()
{
    static uint16_t colours[256];
    for (int i = 0; i < 256; i++)
        colours[i] = i == 0 ? 0 : sprite_palettes::shared[i];
    platform::writeTexturePalette(sharedOffset, colours, 256);
}
} // namespace

uint32_t sharedPaletteParameter()
{
    TextureMemory &m = memory();
    if (sharedGeneration != screen_plan::recipeGeneration() || sharedOffset < 0)
    {
        sharedOffset = m.allocatePalette(TexelFormat::Palette256, 256);
        DL_ASSERT(sharedOffset >= 0, "3D texture palette memory full: no room for the shared sprite palette");
        sharedGeneration = screen_plan::recipeGeneration();
        writeShared();
    }
    return gxPaletteBase(sharedOffset, uint8_t(TexelFormat::Palette256));
}

namespace {
struct SolidColours
{
    uint32_t generation = ~0u; // the recipe they were made in
    uint32_t imageParameter = 0;
    int count = 0;
    uint16_t rgb[MAX_SOLID_COLOURS] = {};
    uint32_t palette[MAX_SOLID_COLOURS] = {};
};
SolidColours solid;
} // namespace

bool solidColour(uint16_t rgb, uint32_t &imageParameter, uint32_t &paletteParameter)
{
    TextureMemory &m = memory();
    if (m.slotMask() == 0)
        return false;
    rgb &= 0x7FFF;
    if (solid.generation != screen_plan::recipeGeneration())
    {
        solid = SolidColours{};
        const TextureAllocation texels = m.allocateTexels(TexelFormat::Palette4, 8, 8);
        if (!texels.valid())
            return false;
        static const uint8_t zeros[16] = {}; // 8x8 texels of entry 0, 2 bits each
        platform::writeTextureMemory(texels.texelOffset, zeros, sizeof zeros);
        GxTextureImage image;
        image.offset = texels.texelOffset;
        image.format = uint8_t(TexelFormat::Palette4);
        image.source = GxTexCoordSource::None; // every texel the same: coordinates don't matter
        solid.imageParameter = gxTextureImage(image);
        solid.generation = screen_plan::recipeGeneration();
    }
    imageParameter = solid.imageParameter;
    for (int i = 0; i < solid.count; i++)
        if (solid.rgb[i] == rgb)
        {
            paletteParameter = solid.palette[i];
            return true;
        }
    if (solid.count == MAX_SOLID_COLOURS)
        return false;
    const int32_t offset = m.allocatePalette(TexelFormat::Palette4, 4);
    if (offset < 0)
        return false;
    const uint16_t colours[4] = {rgb, 0, 0, 0};
    platform::writeTexturePalette(offset, colours, 4);
    solid.rgb[solid.count] = rgb;
    solid.palette[solid.count] = gxPaletteBase(offset, uint8_t(TexelFormat::Palette4));
    paletteParameter = solid.palette[solid.count++];
    return true;
}

Texture3DHolders holders()
{
    Texture3DHolders out;
    const uint32_t generation = screen_plan::recipeGeneration();
    if (sharedGeneration == generation)
        out.sharedPalette = sharedOffset;
    if (solid.generation == generation)
    {
        out.solidTexels = int32_t(solid.imageParameter & 0xFFFFu) << 3; // gxTextureImage: offset / 8
        out.solidColours = solid.count;
        for (int i = 0; i < solid.count; i++)
            out.solidPalettes[i] = int32_t(solid.palette[i]) << 3; // gxPaletteBase, Palette4: offset / 8
    }
    return out;
}

void sharedPaletteChanged()
{
    if (sharedOffset >= 0 && sharedGeneration == screen_plan::recipeGeneration())
        writeShared();
}

void release(UploadedTexture3D &texture)
{
    if (texture.current())
    {
        memory().freeTexels(texture.texels);
        if (texture.paletteOffset >= 0)
            memory().freePalette(texture.paletteOffset);
    }
    texture = UploadedTexture3D{};
}

UploadedRearPlane reserveRearPlane()
{
    TextureMemory &m = memory();
    UploadedRearPlane out;
    UploadedTexture3D *parts[2] = {&out.colours, &out.depths};
    for (int i = 0; i < 2; i++)
    {
        const int slot = 2 + i;
        parts[i]->recipeGeneration = screen_plan::recipeGeneration();
        parts[i]->texels = m.allocateSlot(slot);
        DL_ASSERT(parts[i]->texels.valid(),
                  "rear plane bitmap: texture slot %d is %s (it needs slots 2 and 3 whole: the \"3DAllVram\" recipe)",
                  slot, (m.slotMask() >> slot) & 1 ? "partly taken by textures" : "not mapped by the VRAM recipe");
    }
    return out;
}

void writeRearPlane(const UploadedRearPlane &plane, int firstRow, const uint16_t *colours, const uint16_t *depths,
                    int rows)
{
    if (!plane.colours.current() || !plane.depths.current() || firstRow < 0 || rows <= 0 ||
        firstRow + rows > REAR_PLANE_SIDE)
        return;
    const int32_t at = firstRow * REAR_PLANE_SIDE * 2, bytes = rows * REAR_PLANE_SIDE * 2;
    platform::writeTextureMemory(plane.colours.texels.texelOffset + at, colours, bytes);
    platform::writeTextureMemory(plane.depths.texels.texelOffset + at, depths, bytes);
}

void releaseRearPlane(UploadedRearPlane &plane)
{
    release(plane.colours);
    release(plane.depths);
}

} // namespace textures_3d
