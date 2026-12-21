// The 3D textures in video memory (docs/learning/3d.html, section 5b): the one TextureMemory (the books of
// texture and texture palette memory, platform/three_d/texture_memory.h) and the upload of a texture's 3D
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

#include "duality/platform/three_d/texture_memory.h"
#include "duality/render/textures/texture_3d_data.h"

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

// The rear plane bitmap's two slots (textures_3d::reserveRearPlane): each bitmap REAR_PLANE_SIDE square.
constexpr int REAR_PLANE_SIDE = 256;
struct UploadedRearPlane
{
    UploadedTexture3D colours, depths;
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
uint32_t frameParameter(const UploadedTexture3D &texture, int frameBytes, int frame); // frameBytes: one frame's texels

// A 2D sprite's frames as a 3D texture (2D drawn through 3D, docs/learning/3d.html section 5g): the same
// palette indices, rearranged from the 2D tiles (8x8, tile after tile) into rows, frame by frame:
// 4bpp tiles become Palette16 (two texels a byte, the left one in the low half, as in 2D), 8bpp
// become Palette256. `palette` holds entries 1..colours (entry 0 is transparent in both forms).
// Sizes are a sprite's (8..64, powers of two). Panics like upload() when it doesn't fit; repeat off.
UploadedTexture3D uploadSpriteTiles(const uint8_t *tiles, int width, int height, bool bpp4, int frames,
                                    const uint16_t *palette, int colours);
// The shared sprite palette (render::setPalette, procedural textures' colours) as a 3D palette of 256:
// allocated on first use (per recipe), and kept in step by sharedPaletteChanged. Its PLTT_BASE.
uint32_t sharedPaletteParameter();
void sharedPaletteChanged(); // render::setPalette changed sprite_palettes::shared: written again if in use
// uploadSpriteTiles with `palette` nullptr allocates no palette (paletteParameter left 0: the
// caller sets one, e.g. sharedPaletteParameter()).
// A plain colour as a texture, for Toon and Highlight materials without one (their vertex colour
// is the light level, so the colour must come from a texture; docs/learning/3d.html, section 5h). One 8x8
// Palette4 texel block (all entry 0) shared by every colour, each colour its own 4-entry palette
// (8 bytes). Kept for the recipe (emptied with the books); up to MAX_SOLID_COLOURS colours: false
// past that, or without 3D texture memory.
constexpr int MAX_SOLID_COLOURS = 32;
bool solidColour(uint16_t rgb, uint32_t &imageParameter, uint32_t &paletteParameter);
// Tooling (the resource monitor): what textures_3d holds itself in the books, for the current recipe, as
// byte offsets (-1: nothing). Textures' own uploads are Texture::quadUpload; the rear plane's, whole slots.
struct Texture3DHolders
{
    int32_t solidTexels = -1;   // the solid colours' shared texel block
    int32_t sharedPalette = -1; // the shared sprite palette's copy
    int solidColours = 0;
    int32_t solidPalettes[MAX_SOLID_COLOURS] = {};
};
Texture3DHolders holders();
// One frame of tiles into rows (`texels`: width * height bytes for 8bpp, half for 4bpp).
void untile(const uint8_t *tiles, int width, int height, bool bpp4, uint8_t *texels);
// Its memory back to the books (nothing if it is stale: the books were emptied).
void release(UploadedTexture3D &texture);

// The rear plane bitmap (docs/learning/3d.html, section 5i; shown with gx_control::REAR_PLANE_BITMAP): two
// 256 x 256 bitmaps of halfwords, the colours (rgb15, bit 15 opaque) in texture slot 2 and the
// depths (CLEAR_DEPTH's 15 bits, bit 15 fog) in slot 3. reserveRearPlane takes both slots whole,
// so the recipe must map them (3DAllVram); it panics with a reason when they aren't free.
// writeRearPlane copies `rows` rows of each from `firstRow` on (a row at a time keeps 1 KB of RAM
// busy, not 256 KB). Released with releaseRearPlane.
//
//     UploadedRearPlane plane = textures_3d::reserveRearPlane();
//     for (int y = 0; y < REAR_PLANE_SIDE; y++) { fill(colours, depths, y); textures_3d::writeRearPlane(plane, y, colours, depths); }
UploadedRearPlane reserveRearPlane();
void writeRearPlane(const UploadedRearPlane &plane, int firstRow, const uint16_t *colours, const uint16_t *depths,
                    int rows = 1);
void releaseRearPlane(UploadedRearPlane &plane);

} // namespace textures_3d
