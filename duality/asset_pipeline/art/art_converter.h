// The art converter: Aseprite and PNG images -> textures compiled into the game. PC only.
// Design: docs/learning/art.html. Run by dlscene during the build.
//
// A game's art lives under one folder (ARTDIR, default art/), searched recursively.
// A texture's name is its path there without the extension:
//
//     art/characters/robot.aseprite   ->   "characters/robot"
//
// Reading (readAseprite / readPng) gives RGBA frames and the animations they form:
//   - tags: one animation per tag; a frame is the visible layers, flattened;
//   - no tags, several frames, several top-level layers (or groups): one animation
//     per top-level layer, named after it, from its first to its last cel; a frame
//     is that layer alone (visible or not);
//   - no tags, several frames, one layer: one animation, "default", over all frames;
//   - one frame: a still (no animations).
// Flattening uses normal blending and the layers' and cels' opacity, and never
// includes reference layers.
//
// Baking (bakeArt) makes the hardware's form:
//   1. alpha < 128 becomes transparent, the rest opaque (a warning if any pixel was partial);
//   2. colours become rgb15 (5 bits per channel, rounded), collected over all frames
//      into a sorted palette (so equal colour sets give equal palettes);
//   3. <= 15 colours: 4bpp; <= 255: 8bpp; more: an error;
//   4. the image is centred in the smallest hardware sprite size that holds it;
//   5. each frame is stored as 8x8 tiles in hardware order (4bpp: two pixels per
//      byte, the left one in the low nibble);
//   6. frame durations become frames at 60 per second (rounded, at least 1).
//
// An image larger than 64x64 (in either direction) becomes a background texture
// instead (Background2D, step 6c), after steps 1-2:
//   3. always 8bpp (<= 255 colours); only the first frame (a warning if there are more);
//   4. cut into 8x8 cells (the right and bottom edges padded with transparency);
//      each distinct cell is stored once, also when it repeats flipped (in x, y
//      or both); a map gives each cell's tile (1-based; 0 for a fully transparent
//      cell) and flips. More than 1023 distinct tiles: an error.

#pragma once

#include "duality/asset_pipeline/art/art_image.h"
#include "duality/asset_pipeline/art/texture_3d_converter.h"
#include "duality/asset_pipeline/project/generated_cpp.h"
#include "duality/platform/display_state.h"
#include "duality/render/textures/texture.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// Read an image. Problems go to `errors` as "path: error: ...".
bool readAseprite(const std::string &path, ArtImage &out, std::vector<std::string> &errors);
bool readAsepriteMemory(const void *data, int size, const std::string &path, ArtImage &out,
                        std::vector<std::string> &errors);
bool readPng(const std::string &path, ArtImage &out, std::vector<std::string> &errors);

// A palette cycle as palette entries (render/textures/texture.h, PaletteCycle).
struct BakedCycle
{
    std::vector<uint8_t> entries; // 1-based, in the order the colours travel
    int ticks = 8;                // frames per step
};

// An image in the hardware's form, ready to be written into art.cpp.
struct BakedArt
{
    std::string name;
    bool background = false;            // larger than a sprite: a background texture
    bool bitmap = false;                // a background with too many tiles: a bitmap (pixels row by row in `tiles`)
    int width = 0, height = 0;          // the hardware sprite size (background: = the image's)
    int artWidth = 0, artHeight = 0;    // the image's own size ...
    int offsetX = 0, offsetY = 0;       // ... and where it sits in the sprite
    SpriteFormat format = SpriteFormat::Bpp8;
    std::vector<uint16_t> palette;      // palette entries 1.. (0 is transparent): rgb15, sorted
    int frameCount = 0;
    std::vector<uint8_t> tiles;         // frameCount images, one after another, in tile order
    std::vector<int> frameTicks;        // per frame, in frames at 60 per second
    std::vector<ArtAnimation> animations;
    int partialAlphaPixels = 0;         // pixels that were neither transparent nor opaque
    // Backgrounds: `tiles` holds tileCount distinct 8bpp tiles; `map` one entry per
    // cell, row by row (texture.h, TextureData::map).
    int tileCount = 0;
    std::vector<uint16_t> map;
    std::vector<BakedCycle> cycles; // palette animation (import settings)
    // Import settings "use" (art_import_settings.h): without a 2D form (has2D false) only the
    // name, art size, frames' timing and animations above are set; the 3D form, if made, here.
    bool has2D = true;
    std::optional<BakedTexture3D> texture3D;
    // Import settings "ninePatch": the pieces (render/textures/nine_patch.h), laid out in `tiles`,
    // and frameCount NINE_PATCH_PIECES; width and height are the image's.
    std::optional<NinePatchData> ninePatch;
    int cellsWide() const { return (width + 7) / 8; }
    int cellsHigh() const { return (height + 7) / 8; }

    int bytesPerFrame() const { return width * height * (format == SpriteFormat::Bpp4 ? 1 : 2) / 2; }
};

// Bake an image with "ninePatch" margins (left, top, right, bottom; each 8, 16 or 32) into its
// pieces. One frame; any size that leaves a centre.
bool bakeNinePatch(const ArtImage &image, const std::array<int, 4> &margins, const std::string &name,
                   const std::string &path, BakedArt &out, std::vector<std::string> &errors,
                   std::vector<std::string> &warnings);

// The game's markup colours (project.json's "markupColors", Engine limits): each takes bitmaps 15
// of their 224 colours (render/textures/bitmap_palette.h), so a bitmap may have fewer. The build and
// the editor set it from the project; until then it is the engine's default.
void setMarkupColors(int markupColors);
int bitmapColorLimit(); // 224 - 15 x the markup colours

// Bake an image. `path` is only used in messages. `asBackground`: a background
// texture whatever its size (tile sets, map_converter.h).
bool bakeArt(const ArtImage &image, const std::string &name, const std::string &path, BakedArt &out,
             std::vector<std::string> &errors, std::vector<std::string> &warnings, bool asBackground = false);

// An image without a 2D form (import settings "use": "3d"): only its name, size, frame
// timing and animations, for the Texture that carries the 3D form.
bool bakeArtTiming(const ArtImage &image, const std::string &name, const std::string &path, BakedArt &out,
                   std::vector<std::string> &errors);

// Every .aseprite, .ase and .png file under `root`, recursively, sorted by path
// ('/' separators). Empty if the folder doesn't exist.
std::vector<std::string> findArtFiles(const std::string &root);

// The texture name of a file under `root`: its relative path without the extension.
std::string artName(const std::string &root, const std::string &path);

// Read (by extension) and bake one file.
bool convertArtFile(const std::string &root, const std::string &path, BakedArt &out,
                    std::vector<std::string> &errors, std::vector<std::string> &warnings);

// C++ source defining the textures (the generated art.cpp).
std::string artToCpp(const std::vector<BakedArt> &art);
// The bytes of BitmapMemory (texture.h) a game with this art needs: 0 without bitmaps. Room for all of them
// at once, or for as many as BitmapMemory::MOST_BYTES holds. (They are all 256x256: a smaller picture has too few
// tiles to become one. So a freed one's place fits any other.)
int bitmapMemoryBytes(const std::vector<BakedArt> &art);

// The art run: every image under `root` into the generated art.cpp. A name another file or the
// game's own code already gives a texture is an error.
GeneratedCpp makeArtCpp(const std::string &root);
