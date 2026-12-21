// The 3D texture converter: an image as read by the art converter (art_converter.h) -> its 3D
// form (render/textures/texture_3d_data.h), written into art.cpp beside the 2D one. PC only.
// docs/learning/3d.html, section 5b; docs/3d-plan.md, 3D-3.
//
// Baking (bakeTexture3D):
//   1. Size: each side padded to a power of two, 8..1024, with transparent texels; the image
//      sits top-left (its own size is kept, for the model converter's texture coordinates).
//      Padding is noted as a warning: a repeating (tiled) texture shows it.
//   2. Alpha to 5 bits (the hardware's 32 levels): 0 transparent, 31 opaque, between translucent.
//   3. The format, unless the import settings name one ("format3d"):
//        translucent texels         A5I3 for <= 8 colours, else A3I5 (32 colours)
//        otherwise (on/off alpha)   Palette4 / 16 / 256 for <= 4 / 16 / 256 colours (one fewer
//                                   if any texel is transparent: entry 0 is the transparent one),
//                                   else Palette256 with fewer colours (step 5)
//      Compressed4x4 (3 bits per texel, many colours) only when asked for: it needs a recipe
//      with texture slot 1 (3DBigTextures, 3DAllVram), and the default 3D recipe has none.
//      A named format without per-texel alpha turns translucent texels opaque or transparent
//      (at 50 %), with a warning.
//   4. Colours fit the format: packed by our own code, exactly. The palette is the colours
//      sorted by value (rgb15, rounded like 2D art), entry 0 first; with transparent texels,
//      entry 0 is the transparent one and the colours start at 1.
//   5. Too many colours, or Compressed4x4: ptexconv (third_party/ptexconv) reduces or encodes,
//      without dithering; `reducedFrom` records how many colours there were.
// Frames: every frame of the image, one after another, sharing one palette (for ptexconv the
// frames are stacked into one tall image, at most 1024 texels high).

#pragma once

#include "duality/asset_pipeline/art/art_image.h"
#include "duality/platform/three_d/texel_format.h"
#include "duality/render/textures/texture_3d_data.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// A texture in the hardware's 3D form, ready to be written into art.cpp.
struct BakedTexture3D
{
    TexelFormat format = TexelFormat::Palette256;
    int width = 0, height = 0;       // powers of two
    int artWidth = 0, artHeight = 0; // the image's own size (top-left)
    bool colour0Transparent = false;
    std::vector<uint16_t> palette;   // the hardware palette, entry 0 first
    int frameCount = 0;
    std::vector<uint8_t> texels;     // frameCount images, texelBytes() each
    std::vector<uint16_t> blockIndices; // Compressed4x4: one per 4x4 block, frame after frame
    int sourceColours = 0;           // distinct colours in the image (rgb15, visible texels)
    int reducedFrom = 0;             // > 0: the colours were reduced from this many
    int translucentTexels = 0;       // texels neither transparent nor opaque (5-bit alpha)

    int texelBytesPerFrame() const { return texelBytes(width, height, format); }
    int blockIndexBytesPerFrame() const { return blockIndexBytes(width, height, format); }
    int vramBytes() const { return frameCount * (texelBytesPerFrame() + blockIndexBytesPerFrame()); }
    int paletteBytes() const { return int(palette.size()) * 2; }
    // The engine's view of it (pointing into this object), as art.cpp writes it.
    Texture3DData data() const;
};

// Bake an image's 3D form. `format`: the import settings' "format3d" (nullopt: chosen as above).
// `path` is only used in messages ("path: error: ...").
bool bakeTexture3D(const ArtImage &image, std::optional<TexelFormat> format, const std::string &path,
                   BakedTexture3D &out, std::vector<std::string> &errors, std::vector<std::string> &warnings);

// A folder where bakeTexture3D keeps ptexconv's results between runs, one file per texture keyed by
// its pixels and parameters ("" for none, the default). Compressed4x4 is slow (about 30 s for the
// look test's textures), and the build reruns the model converter for changes that leave the
// textures as they were. dlscene sets it from --texture-cache, the editor to the game's
// build/texture_cache (the same folder); the tests don't.
void setTexture3DCacheFolder(const std::string &folder);

// Bake a greyscale depth image (import settings "depthMap": true, for RearPlane3D) as a Palette256 texture
// whose texel is the grey level itself, 0 black .. 255 white (the mean of red, green and blue), and whose
// palette is the 256 greys in that order, so it still shows as the image. One frame; the padding to a power
// of two is white (far).
bool bakeDepthMap(const ArtImage &image, const std::string &path, BakedTexture3D &out,
                  std::vector<std::string> &errors);

// A frame of a baked texture as RGBA (width x height, row by row), decoded the way the hardware
// reads the format (GBATEK "DS 3D Texture Formats"): tests check the encoders against it, and
// tools preview with it. Alpha: transparent 0, opaque 255, translucent levels scaled to 0..255.
std::vector<Rgba> decodeTexture3D(const Texture3DData &texture, int frame = 0);
