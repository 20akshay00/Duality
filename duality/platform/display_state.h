// DisplayState: what the display hardware should contain this frame.
//
// The renderer (duality/render) fills this in from the scene tree; the
// platform layer copies it into the hardware (platform::present). It is plain
// data with no hardware access, so the renderer's decisions can be tested on
// the PC.
//
// It is shaped like the DS 2D hardware on purpose: per screen, up to 128
// sprite entries (OAM), 32 affine matrices and the maps of two background layers.

#pragma once

#include <cstdint>

enum class Screen : uint8_t
{
    Top = 0,
    Bottom = 1,
};

constexpr int SCREEN_COUNT = 2;
constexpr int MAX_SPRITES = 128; // OAM entries per screen
constexpr int MAX_MATRICES = 32; // affine matrices per screen

// How a sprite's pixels are stored (docs/art.html, section 2):
//   Bpp8: one byte per pixel, a palette index 0-255; the colours come from one of
//         the screen's 16 extended palettes of 256 colours.
//   Bpp4: two pixels per byte (the left one in the low nibble), indices 0-15; the
//         colours come from one of the 16 palettes of 16 in the normal sprite palette.
// Index 0 is transparent in both.
enum class SpriteFormat : uint8_t
{
    Bpp8 = 0,
    Bpp4 = 1,
};

// Sprite VRAM: 128 KB per screen, allocated in blocks of 128 bytes (1D mapping
// with 128-byte granularity: an OAM tile number counts these blocks).
constexpr int SPRITE_VRAM_BYTES = 128 * 1024;
constexpr int SPRITE_BLOCK_BYTES = 128;
constexpr int SPRITE_BLOCKS = SPRITE_VRAM_BYTES / SPRITE_BLOCK_BYTES;

// Bytes of one width x height image, and the blocks it occupies (each frame of
// a texture starts on a block of its own).
constexpr int spriteBytes(int width, int height, SpriteFormat format)
{
    return format == SpriteFormat::Bpp4 ? width * height / 2 : width * height;
}
constexpr int spriteBlocks(int width, int height, SpriteFormat format)
{
    return (spriteBytes(width, height, format) + SPRITE_BLOCK_BYTES - 1) / SPRITE_BLOCK_BYTES;
}

// Where a texture's tiles live in one screen's sprite VRAM: the first block.
// Frame i of a texture starts at value + i * spriteBlocks(...).
struct TileHandle
{
    int32_t value = -1;
    bool valid() const { return value >= 0; }
};

// One hardware sprite.
struct OamEntry
{
    int16_t x = 0, y = 0;           // top-left of the sprite's box, in screen pixels (may be negative)
    uint8_t width = 0, height = 0;  // texture size in pixels (a legal hardware sprite size)
    int8_t matrix = -1;             // affine matrix index, or -1 for none
    bool doubleSize = false;        // box is 2x the texture size (only with a matrix)
    SpriteFormat format = SpriteFormat::Bpp8;
    uint8_t palette = 0;            // 0-15: which palette of the format's 16 (see SpriteFormat)
    TileHandle tiles;               // the frame shown: its first block
};

// Screen -> texture mapping, fx8 raw (256 = 1.0): for a screen pixel at offset
// (x, y) from the sprite's centre, the hardware reads texel
//     u = pa*x + pb*y,   v = pc*x + pd*y
// (GBATEK naming. libnds' oamAffineTransformation takes them as pa, pc, pb, pd.)
struct AffineMatrix
{
    int16_t pa = 256, pb = 0, pc = 0, pd = 256;
    bool operator==(const AffineMatrix &) const = default;
};

// Background layers (docs/text.html). Each screen has tiled layers: 8x8 tiles
// at 4 bits per pixel (32 bytes each, pixel value 0 = transparent), and a map
// with one 16-bit entry per 8x8 cell of the screen:
//     bits 0-9 tile number, bit 10 horizontal flip, bit 11 vertical flip,
//     bits 12-15 which of the 16 background palettes (16 colours each).
// duality uses two layers, both in front of the sprites.
enum class BgLayer : uint8_t
{
    Debug = 0,  // BG0: debug text (font8x8, bottom screen)
    Labels = 1, // BG1: Label nodes (step 5b)
};

constexpr int BG_LAYERS = 2;
constexpr int BG_COLS = 32, BG_ROWS = 24; // the visible cells of a layer's map
constexpr int BG_TILES = 1024;            // tiles a layer can address
constexpr int BG_TILE_BYTES = 32;         // 8x8 pixels at 4 bits

// Priority: 0 is in front. At equal priority sprites are in front of
// backgrounds, and a lower layer number is in front of a higher one.
constexpr int BG_PRIORITY[BG_LAYERS] = {0, 0};
constexpr int SPRITE_PRIORITY = 1;

constexpr uint16_t bgEntry(int tile, int palette, bool flipX = false, bool flipY = false)
{
    return uint16_t(tile | (flipX ? 1 << 10 : 0) | (flipY ? 1 << 11 : 0) | (palette << 12));
}

struct BgMap
{
    uint16_t cells[BG_ROWS][BG_COLS] = {}; // 0: tile 0, which duality keeps blank
};

// Tiles to copy into VRAM this frame, during VBlank: `count` tiles from
// `source` (4bpp, 32 bytes each) to tile numbers first.. of the labels layer.
struct BgTileUpload
{
    const uint8_t *source = nullptr;
    uint16_t first = 0, count = 0;
};

struct ScreenState
{
    OamEntry sprites[MAX_SPRITES];
    uint8_t spriteCount = 0;
    AffineMatrix matrices[MAX_MATRICES];
    uint8_t matrixCount = 0;
    BgMap bg[BG_LAYERS];
    BgTileUpload labelTiles; // label strips redrawn this frame
    BgMap &operator[](BgLayer layer) { return bg[int(layer)]; }
    const BgMap &operator[](BgLayer layer) const { return bg[int(layer)]; }
};

struct DisplayState
{
    ScreenState screens[SCREEN_COUNT];
    ScreenState &operator[](Screen s) { return screens[int(s)]; }
    const ScreenState &operator[](Screen s) const { return screens[int(s)]; }
};

// Where each screen sits in world space. World y runs down across both
// screens: the top screen, then a gap, then the bottom screen.
struct ScreenLayout
{
    int width = 256;
    int height = 192;
    int worldTop[SCREEN_COUNT] = {0, 192 + 64}; // world y of each screen's top edge (64 px gap)
};
