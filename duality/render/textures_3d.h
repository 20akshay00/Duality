// The 3D textures in video memory (docs/3d.html, section 5b): the one TextureMemory (the books of
// texture and texture palette memory, render/texture_memory.h) and the upload of a texture's 3D
// form into the banks the VRAM recipe gives to 3D.
//
//     UploadedTexture3D t = textures_3d::upload(data);    // while loading: copied at once
//     gx.textureImage(t.imageParameter);  gx.paletteBase(t.paletteParameter);
//     ...
//     textures_3d::release(t);
//
// The books follow the recipe: a recipe change (screen_plan::change) empties them, and an upload
// made before it is stale (current() false): its holder uploads it again. The copy lends the banks
// to the CPU for a moment, so the 3D picture may show a frame's glitch: upload while loading.

#pragma once

#include "duality/render/texture_3d_data.h"
#include "duality/render/texture_memory.h"

#include <cstdint>

struct UploadedTexture3D
{
    TextureAllocation texels;
    int32_t paletteOffset = -1; // in palette memory; -1: none (Direct)
    uint32_t imageParameter = 0;   // TEXIMAGE_PARAM (frame 0; frame n: frameParameter)
    uint32_t paletteParameter = 0; // PLTT_BASE
    uint32_t recipeGeneration = 0; // screen_plan::recipeGeneration() when uploaded
    bool valid() const { return texels.valid(); }
    bool current() const; // valid, and the recipe hasn't changed since
};

namespace textures_3d {

// The books, for the current recipe (emptied when it changes).
TextureMemory &memory();

// The texture's `frames` frames (one after another, as Texture3DData holds them) and its palette
// into 3D memory. `repeat`: texture coordinates past the edge wrap (else they clamp). Panics
// with the free space when it doesn't fit, or if the recipe gives 3D no texture memory.
UploadedTexture3D upload(const Texture3DData &data, int frames = 1, bool repeat = true);
// Frame n's TEXIMAGE_PARAM.
uint32_t frameParameter(const UploadedTexture3D &texture, const Texture3DData &data, int frame);
// Its memory back to the books (nothing if it is stale: the books were emptied).
void release(UploadedTexture3D &texture);

} // namespace textures_3d
