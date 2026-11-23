// DisplayState: what the display hardware should contain this frame.
//
// The renderer (duality/render) fills this in from the scene tree; the
// platform layer copies it into the hardware (platform::present). It is plain
// data with no hardware access, so the renderer's decisions can be tested on
// the PC.
//
// It is shaped like the DS sprite hardware on purpose: per screen, up to 128
// sprite entries (OAM) and 32 affine matrices.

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

// Where a texture's tiles live in one screen's sprite VRAM. Opaque: only the
// platform layer interprets the value.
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
    TileHandle tiles;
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

struct ScreenState
{
    OamEntry sprites[MAX_SPRITES];
    uint8_t spriteCount = 0;
    AffineMatrix matrices[MAX_MATRICES];
    uint8_t matrixCount = 0;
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
