// DisplayState: what the display hardware should contain this frame.
//
// The renderer (duality/render) fills this in from the scene tree; the
// platform layer copies it into the hardware (platform::present). It is plain
// data with no hardware access, so the renderer's decisions can be tested on
// the PC.
//
// It is shaped like the DS 2D hardware on purpose: per screen, up to 128
// sprite entries (OAM), 32 affine matrices, the maps of two tiled background
// layers (text) and two image layers.

#pragma once

#include "duality/platform/three_d/gx_command.h"

#include <cstdint>

// The DS's two 2D engines. Each has its own sprites (OAM), VRAM, palettes, background
// layers and effects, and drives one screen: the main engine the top one, the sub engine
// the bottom one, until the stage swaps them (DisplayState::mainOnBottom; one register
// bit). Everything below the scene stage is per engine: DisplayState, the renderer, the
// platform, VRAM and palettes, screen effects, a Dual scene's world halves (ScreenLayout).
enum class Engine : uint8_t
{
    Main = 0,
    Sub = 1,
};

constexpr int ENGINE_COUNT = 2;

// A physical screen, as the player sees it: the stylus is always on the bottom one. Only
// the scene stage (nodes/tree/scene_stage.h) and scene files speak of these; it maps
// them to engines (SceneStage::engineOn).
enum class Screen : uint8_t
{
    Top = 0,
    Bottom = 1,
};

// The engines' world halves, as a mask (a node's `screens` property, a tree's drawn
// engines): Top is the main engine's half (the top screen until a swap), Bottom the sub
// engine's. Registered for scene files in nodes/2d/canvas/sprite2d.h.
/// Which of the two screens something appears on. It also decides which screens' memory holds its
/// graphics, so Both costs VRAM on each.
enum class Screens : uint8_t
{
    /// None (a scene tree with nothing loaded).
    None = 0,
    /// The top screen only.
    Top = 1,
    /// The bottom (touch) screen only.
    Bottom = 2,
    /// Both screens: what is shown depends on where it is in the world.
    Both = 3,
};

constexpr bool includes(Screens set, Engine engine) { return (uint8_t(set) >> uint8_t(engine)) & 1; }
constexpr Screens screensOf(Engine engine) { return engine == Engine::Main ? Screens::Top : Screens::Bottom; }
constexpr Screens operator|(Screens a, Screens b) { return Screens(uint8_t(a) | uint8_t(b)); }
constexpr int MAX_SPRITES = 128; // OAM entries per screen
constexpr int MAX_MATRICES = 32; // affine matrices per screen

// How a sprite's pixels are stored (docs/learning/art.html, section 2):
//   Bpp8:   one byte per pixel, a palette index 0-255; the colours come from one of
//           the screen's 16 extended palettes of 256 colours.
//   Bpp4:   two pixels per byte (the left one in the low nibble), indices 0-15; the
//           colours come from one of the 16 palettes of 16 in the normal sprite palette.
//   Bitmap: a bitmap sprite: two bytes per pixel, rgb15 with bit 15 set where it is
//           opaque; row by row, not in tiles. No palette; its own alpha (OamEntry). The
//           renderer makes these from Bpp4/Bpp8 textures (render/2d/bitmap_sprites.h).
// Index 0 is transparent in Bpp4 and Bpp8.
enum class SpriteFormat : uint8_t
{
    Bpp8 = 0,
    Bpp4 = 1,
    Bitmap = 2,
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
    return format == SpriteFormat::Bpp4 ? width * height / 2 : format == SpriteFormat::Bitmap ? width * height * 2
                                                                                             : width * height;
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
    uint8_t priority = 1;           // 1: in front of both image layers; 2: between them; 3: behind both
    bool translucent = false;       // semi-transparent (OAM mode 1): blends with what's under it at the
                                    // screen's alpha (ScreenEffects), whatever the colour effect
    bool window = false;            // OAM mode 2: not drawn; its opaque pixels are the object window
    uint8_t alpha = 15;             // Bitmap only (OAM mode 3): 1..15, blended with what's under it at
                                    // (alpha + 1) / 16, whatever the screen's alpha; 15 is opaque
    bool mosaic = false;            // takes part in the screen's sprite mosaic (Node2D::mosaic)
};

// Engine -> texture mapping, fx8 raw (256 = 1.0): for a screen pixel at offset
// (x, y) from the sprite's centre, the hardware reads texel
//     u = pa*x + pb*y,   v = pc*x + pd*y
// (GBATEK naming. libnds' oamAffineTransformation takes them as pa, pc, pb, pd.)
struct AffineMatrix
{
    int16_t pa = 256, pb = 0, pc = 0, pd = 256;
    bool operator==(const AffineMatrix &) const = default;
};

// Background layers (docs/learning/text.html). Each screen has tiled layers: 8x8 tiles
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
// backgrounds, and a lower layer number is in front of a higher one. Text is in
// front of everything; each sprite has its own (OamEntry::priority: 1, 2 or 3,
// from its z against the image layers'). Between sprites the hardware goes by
// OAM index, whatever their priorities, so the renderer keeps sprites in front
// (lower priority numbers) at lower indices.
constexpr int BG_PRIORITY[BG_LAYERS] = {0, 0};
// The 3D picture (the main engine's BG0 with the 3D role): behind all 2D, sprites included
// (until 3D-8 gives 3D a place by z).
constexpr int THREE_D_PRIORITY = 3;

constexpr uint16_t bgEntry(int tile, int palette, bool flipX = false, bool flipY = false)
{
    return uint16_t(tile | (flipX ? 1 << 10 : 0) | (flipY ? 1 << 11 : 0) | (palette << 12));
}

struct alignas(4) BgMap // (compared a word at a time: platform.cpp, sameMap)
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

// Image layers (step 6c, docs/learning/art.html section 8): BG2 and BG3 show Background2D
// images, behind all sprites. Their tiles are 8x8 at 8 bits per pixel (64 bytes),
// from one pool per screen that both layers share: 1024 tiles, of which tile 0
// stays blank (an empty cell). Colours come from the 16 extended background
// palettes of 256 (map entry bits 12-15 pick one).
/// One of a screen's two image layers, behind all text and in front of or behind sprites by
/// z. Each shows one image per screen: a tile map, a background or the keyboard.
enum class ImageLayer : uint8_t
{
    /// The front layer.
    Front = 0, // BG2
    /// The back layer, behind Front.
    Back = 1,  // BG3, behind BG2
};

constexpr int IMAGE_LAYERS = 2;
constexpr int IMAGE_TILES = 1024;     // the pool, per screen (a map entry has 10 bits of tile number)
constexpr int IMAGE_TILE_BYTES = 64;  // 8x8 pixels at 8 bits
constexpr int IMAGE_PRIORITY[IMAGE_LAYERS] = {1, 2}; // sprites go in front, between or behind (OamEntry::priority)

// What an image layer shows: a window of the image's cells, in a map of up to
// 64 x 64 cells (512 x 512 pixels: the layers are extended rotation backgrounds).
// Unturned, the window is 33 x 25 cells, because a scrolled screen shows parts of
// one more column and row; turned or scaled, it holds the cells around what the
// turned screen sees (at most 64 x 64: a far zoomed-out image is clipped). The
// renderer writes only these, so an image is clipped at the window's edges and may
// be of any size (only its distinct tiles must fit). Cells outside the window are
// blank.
//
// Unturned, the map is a ring (F8): the image's cell (c, r) sits at (c & 63, r & 63)
// and the layer wraps, so a scroll by one cell changes one column or row of the map,
// not the whole window. Turned, scaled or placed by a LayerEffect, the window starts
// at the map's cell (0, 0).
constexpr int IMAGE_COLS = BG_COLS + 1, IMAGE_ROWS = BG_ROWS + 1; // the unturned window
constexpr int IMAGE_MAP_CELLS = 64;                                 // the map's side, in cells
struct ImageMap
{
    uint16_t cells[IMAGE_MAP_CELLS][IMAGE_MAP_CELLS] = {}; // bgEntry(); 0: blank
    uint8_t cols = 0, rows = 0;                            // the window's size, in cells
};

// An image layer this frame. The window is kept by the renderer, not copied into
// every frame's state; its version changes whenever its cells do (when the image
// moves to another cell, not on every pixel), so the platform copies it into VRAM
// only then. The placement is set every frame: screen pixel (x, y) shows map pixel
//     ((refX + pa * x + pb * y) >> 8, (refY + pc * x + pd * y) >> 8)
// (the extended rotation registers BGxPA-PD, BGxX / BGxY: matrix entries in 1/256,
// the reference point in 1/256 pixel). Outside the map: transparent. No map: blank.
struct ImagePlacement
{
    int16_t pa = 256, pb = 0, pc = 0, pd = 256;
    int32_t refX = 0, refY = 0;
    bool operator==(const ImagePlacement &) const = default;
};
static_assert(sizeof(ImagePlacement) == 16, "the registers BGxPA .. BGxY");

struct ImageLayerState
{
    const ImageMap *map = nullptr;
    uint32_t version = 0;
    ImagePlacement placement;
    bool wrap = false; // the map repeats beyond its edges (BGxCNT bit 13), else nothing shows there
    // What changed: since version `changedSince`, only the map's rows in `changedRows` and its columns
    // in `changedCols` (bit n: row or column n). See imageMapCopy.
    uint64_t changedRows = 0, changedCols = 0;
    uint32_t changedSince = 0;
    // A Bitmap layer (the screen plan): its picture, bitmap palette entries row by row (width x
    // height, from the layer's top-left; the rest of its 256 x 256 transparent). When `version`
    // changes, rows [changedTop, changedBottom) are copied into VRAM; `fresh`: the layer
    // cleared first (another picture, or none). The placement as an Image layer's.
    const uint8_t *bitmap = nullptr;
    uint16_t bitmapWidth = 0, bitmapHeight = 0;
    // A Camera layer: its picture, an rgb15 per pixel, 256 a row (bit 15 set: opaque), instead of `bitmap`; the rest
    // of the above is the same.
    const uint16_t *directBitmap = nullptr;
    uint16_t changedTop = 0, changedBottom = 0;
    bool fresh = false;
};

// Which parts of an Image layer's map a platform copies into VRAM, holding `shownVersion`:
// nothing when it's current; the changed rows and columns when it holds the version they
// changed from; otherwise (a frame it never presented) every row.
struct ImageMapCopy
{
    uint64_t rows = 0, cols = 0; // bit n: row or column n
};
inline ImageMapCopy imageMapCopy(const ImageLayerState &image, uint32_t shownVersion)
{
    if (image.version == shownVersion)
        return {};
    if (image.changedSince == shownVersion)
        return {image.changedRows, image.changedCols};
    return {~uint64_t(0), 0};
}

// Engine effects (step 8a, docs/learning/transitions.html section 2): the last stages of
// the 2D engine, set once per frame.
//
//   brightness  master brightness, the whole picture: -16 black .. 0 .. 16 white
//               (MASTER_BRIGHT, on 6-bit intensities).
//   effect      the colour effect, on the layers in `targets` only: brighten
//               I + (31 - I) * level / 16, or darken I - I * level / 16 (BLDCNT,
//               BLDY). One per screen.
//   alpha       alpha blending (BLDCNT mode 1, BLDALPHA): a pixel of a layer in
//               `alphaTargets`, or of a translucent sprite, is mixed with the pixel
//               under it (any layer but the debug text, or the backdrop):
//               min(31, (A * alpha + B * (16 - alpha)) / 16). One level per screen,
//               shared by everything translucent on it. While a brighten / darken
//               effect is on, the layers draw opaque; translucent sprites still blend.
//   mosaic      block size 1..16 on BG1-3 and every sprite (MOSAIC); 1 = off: the whole
//               screen (a transition). The debug text (BG0) never takes part. Nodes
//               pixelate on their own (Node2D::mosaic): the layers in mosaicLayers at
//               layerMosaic, the sprites marked OamEntry::mosaic at spriteMosaic. The
//               hardware has one size for layers and one for sprites: the larger wins
//               (mosaicSizes below).
enum class ColorEffect : uint8_t
{
    None = 0,
    Brighten = 2, // BLDCNT's mode values
    Darken = 3,
};

// What a colour effect applies to: BLDCNT's first-target bits.
namespace fx_target {
constexpr uint8_t BG0 = 1 << 0, BG1 = 1 << 1, BG2 = 1 << 2, BG3 = 1 << 3, OBJ = 1 << 4, BACKDROP = 1 << 5;
}

constexpr int MAX_BRIGHTNESS = 16;
constexpr int MAX_EFFECT_LEVEL = 16;
constexpr int MAX_MOSAIC = 16;

// A window mask (step 8c: iris and wipe, docs/learning/transitions.html section 5): per line,
// the two spans of pixels that windows 0 and 1 hide, as the registers hold them:
// WIN0H in the low 16 bits, WIN1H in the high 16 (adjacent registers, so the DMA
// copies one word per line). Each is (X1 << 8) | X2 for the pixels X1 <= x < X2,
// where X2 = 0 means 256 and 0 means no window on that line; a window is at most
// 255 pixels wide. One entry more than the lines: the HBlank after the last line
// also copies one.
struct WindowMask
{
    uint32_t lines[192 + 1];
};

constexpr uint16_t maskSpan(int x1, int x2) // pixels x1 <= x < x2 (0 <= x1 < x2 <= 256, at most 255 wide)
{
    return x1 >= x2 ? 0 : uint16_t((x1 << 8) | (x2 & 0xFF));
}

// Inside a maskSpan? (X2 = 0 means 256; an empty span masks nothing.)
constexpr bool inMaskSpan(uint16_t span, int x)
{
    if (span == 0)
        return false;
    const int x1 = span >> 8, x2 = (span & 0xFF) ? (span & 0xFF) : 256;
    return x >= x1 && x < x2;
}

struct ScreenEffects
{
    int8_t brightness = 0;
    ColorEffect effect = ColorEffect::None;
    uint8_t targets = 0; // fx_target bits
    uint8_t level = 0;   // 0..16
    uint8_t mosaic = 1;  // 1..16
    uint8_t mosaicLayers = 0;            // fx_target bits (BG1..BG3) of layers pixelated by their nodes
    uint8_t layerMosaic = 1, spriteMosaic = 1; // their sizes, 1..16
    uint8_t alphaTargets = 0; // fx_target bits: the image layers (BG2, BG3) drawn translucent
    uint8_t alpha = 16;       // 0..16: how much of a translucent pixel shows (16: opaque)
    // A slide (Transition::slide) moved the picture by (slideX, slideY) pixels. The renderer
    // has moved the sprites and image layers already (ScreenLayout::shiftX / shiftY); the
    // platform moves the text layer (BG1) with its scroll registers. The debug text stays.
    int16_t slideX = 0, slideY = 0;
    // The echo (display capture, main engine only): the screen shows the picture blended
    // with the last one it showed, `echo` sixteenths of the old (0: off, 1..15). Moving
    // things leave fading trails. While on, the main engine's sprites have 64 KB of VRAM.
    uint8_t echo = 0;
    // With a mask: inside its spans no layer shows and the colour effect applies
    // (the transition sets it: the backdrop to black or white); outside, every layer
    // shows and no colour effect does.
    const WindowMask *mask = nullptr;
    // The mask only hides (a slide's uncovered strip): outside it, the colour effect and
    // alpha blending still apply (WINOUT's effect bit).
    bool maskKeepsEffects = false;
    bool operator==(const ScreenEffects &) const = default;
};

// The compositor's windows (docs/learning/compositor.html): window 0, window 1 and the object
// window (the opaque pixels of sprites drawn as a window, OamEntry::window) each choose
// what shows inside them; everything else is "outside". Where they overlap, window 0
// wins, then window 1, then the object window. A region's rule is WININ / WINOUT's
// bits: the layers it shows and whether colour effects (dim, alpha) apply there.
namespace window_rule {
constexpr uint8_t BG0 = 1 << 0, BG1 = 1 << 1, BG2 = 1 << 2, BG3 = 1 << 3, OBJ = 1 << 4, EFFECTS = 1 << 5;
constexpr uint8_t ALL = 0x3F;
} // namespace window_rule
enum class Window : uint8_t
{
    W0,
    W1,
    Object,
};
constexpr int WINDOWS = 3;
struct WindowState
{
    bool enabled[WINDOWS] = {};
    uint8_t inside[WINDOWS] = {window_rule::ALL, window_rule::ALL, window_rule::ALL};
    uint8_t outside = window_rule::ALL;
    bool any() const { return enabled[0] || enabled[1] || enabled[2]; }
    bool operator==(const WindowState &) const = default;
};

// One line's registers, as the hardware lays them out from 0x04000010 (the sub engine's
// from 0x04001010) to 0x04000057: every register the compositor uses but the master
// brightness and the layers' controls. What the HBlank DMA copies before each line is drawn,
// when anything changes from line to line (a window's shape, a line effect, a transition's
// mask): the first 52 bytes (13 words: scroll, placement, window edges) when only those
// vary, all 72 (18 words) when the window rules, mosaic or blending vary too. Line 0's are
// written in VBlank. The renderer fills every field (from the frame's state, encoded by the
// functions below, then the effects); the PC host reads them back line by line.
struct LineState
{
    // BG0HOFS: with 3D on BG0, the 3D picture's horizontal scroll (the hardware has no vertical one for it;
    // BG0VOFS stays 0, as the debug text layer on BG0 expects). 0 unless a line effect moves it.
    uint16_t threeDScrollX = 0, bg0ScrollY = 0;
    uint16_t labelScrollX = 0, labelScrollY = 0; // BG1HOFS / VOFS: the text layer's scroll
    uint16_t textOnly[4] = {};                   // BG2/BG3 HOFS / VOFS: unused by rotation layers
    ImagePlacement images[IMAGE_LAYERS];         // BG2PA .. BG2Y, BG3PA .. BG3Y
    uint16_t window0 = 0, window1 = 0;           // WIN0H, WIN1H: maskSpan() edges on this line
    uint16_t window0V = 192, window1V = 192;     // WIN0V, WIN1V: (top << 8) | bottom: the whole screen
    uint16_t windowIn = 0, windowOut = 0;        // WININ, WINOUT: the regions' rules (window_rule bits)
    uint16_t mosaic = 0;                         // MOSAIC: block sizes - 1 (encodeMosaic)
    uint16_t unused0 = 0;                        // 0x4E: nothing there
    uint16_t blendControl = 0;                   // BLDCNT (encodeBlendControl)
    uint16_t blendAlpha = 16;                    // BLDALPHA: EVA | EVB << 8
    uint16_t blendFade = 0;                      // BLDY: the brighten / darken level
    uint16_t unused1 = 0;                        // 0x56: nothing there
};
static_assert(sizeof(LineState) == 72, "BG0HOFS .. BLDY");
constexpr int LINE_SHORT_WORDS = 13, LINE_WORDS = 18; // BG0HOFS .. WIN1H; .. BLDY
struct LineTable
{
    LineState lines[192 + 1]; // one more: the HBlank after the last line copies one too
    uint8_t words = LINE_SHORT_WORDS; // what varies: LINE_SHORT_WORDS, or LINE_WORDS
    // The backdrop's colour line by line (palette entry 0, another DMA): a gradient. One
    // screen at a time has one (the renderer picks the main engine's).
    bool hasBackdrop = false;
    uint16_t backdrop[192 + 1] = {};
};

// The mosaic the hardware gets (MOSAIC, BGxCNT bit 6, OAM's mosaic bit): the screen's
// own (a transition) pixelates everything; otherwise only what the nodes asked for.
struct MosaicSizes
{
    int layers = 1, sprites = 1; // block sizes
    uint8_t layerBits = 0;       // fx_target bits of the layers that take part (BG1..BG3)
    bool allSprites = false;     // every sprite takes part, not only those marked
};
constexpr MosaicSizes mosaicSizes(const ScreenEffects &e)
{
    const int screen = e.mosaic < 1 ? 1 : e.mosaic > MAX_MOSAIC ? MAX_MOSAIC : e.mosaic;
    MosaicSizes m;
    m.layers = screen > e.layerMosaic ? screen : e.layerMosaic;
    m.sprites = screen > e.spriteMosaic ? screen : e.spriteMosaic;
    m.layerBits = screen > 1 ? uint8_t(fx_target::BG1 | fx_target::BG2 | fx_target::BG3) : e.mosaicLayers;
    m.allSprites = screen > 1;
    return m;
}

// The registers as the frame's state sets them (the DS writes them in VBlank; the line
// table starts from them). The second targets (what translucent pixels blend with) are
// always every layer but the debug text, and the backdrop.
constexpr uint16_t BLEND_SECOND_TARGETS =
    uint16_t((fx_target::BG1 | fx_target::BG2 | fx_target::BG3 | fx_target::OBJ | fx_target::BACKDROP) << 8);
constexpr uint16_t BLEND_MODE_ALPHA = 1 << 6, BLEND_MODE_SHIFT = 6;
constexpr uint16_t encodeBlendControl(const ScreenEffects &e)
{
    // One mode per engine: brighten / darken (its targets), else alpha (the translucent layers).
    if (e.effect != ColorEffect::None)
        return uint16_t(uint16_t(e.effect) << BLEND_MODE_SHIFT | (e.targets & 0x3F) | BLEND_SECOND_TARGETS);
    if (e.alphaTargets)
        return uint16_t(BLEND_MODE_ALPHA | (e.alphaTargets & 0x3F) | BLEND_SECOND_TARGETS);
    return BLEND_SECOND_TARGETS; // translucent sprites blend in any mode
}
constexpr uint16_t encodeBlendAlpha(int alpha) // EVA = alpha, EVB = 16 - alpha
{
    const int eva = alpha < 0 ? 0 : alpha > 16 ? 16 : alpha;
    return uint16_t(eva | (16 - eva) << 8);
}
constexpr uint16_t encodeMosaic(const MosaicSizes &m)
{
    const int l = m.layers - 1, o = m.sprites - 1;
    return uint16_t(l | l << 4 | o << 8 | o << 12);
}
constexpr uint16_t encodeWindowIn(const WindowState &w) { return uint16_t(w.inside[0] | w.inside[1] << 8); }
constexpr uint16_t encodeWindowOut(const WindowState &w) { return uint16_t(w.outside | w.inside[2] << 8); }

struct ScreenState
{
    OamEntry sprites[MAX_SPRITES];
    uint8_t spriteCount = 0;
    AffineMatrix matrices[MAX_MATRICES];
    uint8_t matrixCount = 0;
    BgMap bg[BG_LAYERS];
    ImageLayerState images[IMAGE_LAYERS];
    BgTileUpload labelTiles; // label strips redrawn this frame
    ScreenEffects effects;
    WindowState windows;
    const LineTable *lines = nullptr; // per-line registers; none: images[]' placement and the slide
    BgMap &operator[](BgLayer layer) { return bg[int(layer)]; }
    const BgMap &operator[](BgLayer layer) const { return bg[int(layer)]; }
    // The window an image layer shows (a blank one if it has none).
    const ImageMap &operator[](ImageLayer layer) const
    {
        static const ImageMap blank;
        const ImageMap *m = images[int(layer)].map;
        return m ? *m : blank;
    }
};

// Line y's registers: the line table's, or (without one) the frame's, with each rotation
// layer's reference point moved by (pb, pd) per line, as the hardware moves it.
inline LineState lineRegisters(const ScreenState &s, int y)
{
    if (s.lines)
        return s.lines->lines[y];
    LineState l;
    l.labelScrollX = uint16_t(-s.effects.slideX);
    l.labelScrollY = uint16_t(-s.effects.slideY);
    for (int layer = 0; layer < IMAGE_LAYERS; layer++)
    {
        ImagePlacement p = s.images[layer].placement;
        const int line = y < 192 ? y : 0;
        p.refX += p.pb * line;
        p.refY += p.pd * line;
        l.images[layer] = p;
    }
    l.windowIn = encodeWindowIn(s.windows);
    l.windowOut = encodeWindowOut(s.windows);
    l.mosaic = encodeMosaic(mosaicSizes(s.effects));
    l.blendControl = encodeBlendControl(s.effects);
    l.blendAlpha = encodeBlendAlpha(s.effects.alpha);
    l.blendFade = uint16_t(s.effects.level > MAX_EFFECT_LEVEL ? MAX_EFFECT_LEVEL : s.effects.level);
    return l;
}

// The 3D engine this frame (docs/learning/3d.html, section 4): the command list and the registers the
// rendering engine reads for the whole picture. Only the main engine shows 3D (its BG0, when its
// screen plan gives BG0 the 3D role); without that role the list is ignored.
//   geometry     the frame's commands, finished (SWAP_BUFFERS last); nullptr: no 3D this frame
//   control      DISP3DCNT: gx_control bits (texture mapping, alpha blending, fog, ...)
//   clearColor   CLEAR_COLOR (gxClearColor): what shows where no polygon is, and how opaque
//   clearDepth   CLEAR_DEPTH: the rear plane's depth
// The list's picture shows from the next VBlank on, with the 2D state presented with it.
class GeometryList;
struct ThreeDState
{
    const GeometryList *geometry = nullptr;
    // Whose picture the list draws: the main engine's, or with dual-screen 3D (vram_recipe.h,
    // CaptureBanks) either engine's, by turns. The platform shows it on that engine's screen.
    Engine picture = Engine::Main;
    // Render-to-texture (vram_recipe.h, CaptureBanks::viewports): 0..VIEWPORT_COUNT - 1: the list draws that
    // SubViewport's picture into the top left VIEWPORT_SIZE square, captured into its place in the
    // ViewportCapture bank and not shown (the main engine shows its last picture); -1: the scene's.
    int8_t viewport = -1;
    // Multipass (vram_recipe.h, CaptureBanks::multipass): the half of the picture the list draws, Left on
    // one frame and Right (the same list, GeometryList::drawHalf) on the next. The platform captures the
    // left half, adds the right half to it, and shows the whole picture while the next one is drawn.
    ScreenHalf half = ScreenHalf::Whole;
    uint16_t control = 0x0009;     // gx_control::DEFAULT: textures, alpha blending
    uint32_t clearColor = 0;       // black, transparent: the 2D layers behind show through
    uint16_t clearDepth = 0x7FFF;  // GX_CLEAR_DEPTH_FAR
    // CLRIMAGE_OFFSET (with gx_control::REAR_PLANE_BITMAP): the rear plane bitmap's scroll, x in
    // bits 0-7, y in bits 8-15; the 256 x 256 bitmaps (texture slots 2 and 3) wrap.
    uint16_t rearPlaneOffset = 0;
    uint8_t alphaTestReference = 0; // ALPHA_TEST_REF: with gx_control::ALPHA_TEST, pixels of alpha <= this aren't drawn
    // BG0's priority (0..3) among the 2D layers: THREE_D_PRIORITY (behind all 2D) unless sprites are
    // drawn as quads, which place it by their z as a sprite is placed (the renderer).
    uint8_t priority = THREE_D_PRIORITY;
    // TOON_TABLE: 32 rgb15 colours, indexed by a ToonHighlight polygon's vertex red. With
    // gx_control::HIGHLIGHT they are added (overbright quads, the renderer's); else they replace the
    // vertex colour (toon shading).
    uint16_t toonTable[32] = {};
    // Fog (with gx_control::FOG; the shift is DISP3DCNT bits 8-11, in `control`): FOG_COLOR
    // (rgb15, alpha in bits 16-20), FOG_OFFSET (15 bits), FOG_TABLE (32 densities, 0..127).
    // render/3d/fog_table.h works them out from metres.
    uint32_t fogColor = 0;
    uint16_t fogOffset = 0;
    uint8_t fogTable[32] = {};
    // EDGE_COLOR (with gx_control::EDGE_MARKING): entry n outlines polygon IDs 8n..8n+7.
    uint16_t edgeColors[8] = {};
};

struct DisplayState
{
    // Per 2D engine: [Top] is the main engine, [Bottom] the sub engine, which drive the
    // top and the bottom screen unless mainOnBottom swaps them (scene_stage.h).
    ScreenState screens[ENGINE_COUNT];
    bool mainOnBottom = false; // the main engine drives the bottom screen
    ThreeDState threeD;        // the main engine's 3D
    ScreenState &operator[](Engine s) { return screens[int(s)]; }
    const ScreenState &operator[](Engine s) const { return screens[int(s)]; }
};

// Where each screen sits in world space. World y runs down across both
// screens: the top screen, then a gap, then the bottom screen.
struct ScreenLayout
{
    int width = 256;
    int height = 192;
    int worldTop[ENGINE_COUNT] = {0, 192 + 64}; // world y of each screen's top edge (64 px gap)
    // Drawing only (a slide, transition.h): each engine's sprites and image layers moved by this
    // many pixels. Input, cameras and labels' placement ignore it.
    int shiftX[ENGINE_COUNT] = {}, shiftY[ENGINE_COUNT] = {};
};
