// Texture pixels as ordinary images, for tools that draw a game's art themselves
// (the editor's world view, docs/editor-plan.md, section 5.6). PC only.
//
// The engine keeps art the way the DS hardware wants it: palette indices in 8x8
// tiles (texture.h), backgrounds as distinct tiles plus a map of cells, tile maps as
// cells naming a tile set's tiles. These functions undo that into row-by-row
// 0xAARRGGBB pixels (0 = transparent), with the same colours the DS shows
// (DisplayEmulator::toArgb).

#pragma once

#include "duality/render/2d/tile_map_data.h"
#include "duality/render/text/font.h"
#include "duality/render/textures/texture.h"

#include <cstdint>
#include <vector>

struct PixelImage
{
    int width = 0, height = 0;
    std::vector<uint32_t> pixels; // width * height, row by row, 0xAARRGGBB
};

// DS colour (5 bits per channel) -> opaque 0xFFRRGGBB, as the display emulator shows it.
uint32_t argbOf(uint16_t rgb15);

// A sprite texture's frame. A procedural texture is drawn by its generator, with
// `sharedPalette` (256 rgb15 entries: the shared sprite palette, render::setPalette);
// nullptr gives a grey ramp. A background texture: its whole image (`frame` ignored).
PixelImage texturePixels(const Texture &texture, int frame, const uint16_t *sharedPalette = nullptr);

// One tile of a tile set (tileSize square), as the set's image shows it.
PixelImage tilePixels(const TileSet &tileSet, int tile);

// A whole tile map layer: width x height tiles, each cell's tile with its flips; empty
// cells transparent. Animated tiles show their first frame (the tile itself).
PixelImage tileMapPixels(const TileMapData &map);

// One line of text in a font, as a Label draws it: ink in `ink`, the outline or shadow
// in `edge`. Its height is the font's line height.
PixelImage textPixels(const Font &font, const char *text, uint16_t ink, uint16_t edge);
