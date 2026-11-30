#include "duality/render/textures_3d.h"

#include "duality/core/assert.h"
#include "duality/platform/gx_command.h"
#include "duality/platform/platform.h"
#include "duality/render/screen_plan_change.h"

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
    // The offset is bits 0-15, in 8-byte steps: frame n starts n frames' bytes further on.
    const uint32_t step = uint32_t(data.texelBytesPerFrame() >> 3) * uint32_t(frame);
    return (texture.imageParameter & ~0xFFFFu) | ((texture.imageParameter + step) & 0xFFFFu);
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

} // namespace textures_3d
