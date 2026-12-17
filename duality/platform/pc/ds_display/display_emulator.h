// DisplayEmulator: a software copy of the parts of the DS display the engine
// uses, so the PC host can draw exactly what the DS would. PC only.
//
// Per screen it keeps what the DS keeps in hardware:
//   - sprite VRAM: as much as the VRAM recipe gives (128 KB with the 2D one),
//     allocated in 128-byte blocks (as with 1D/128 mapping)
//     by the same BlockAllocator as the DS, so "sprite VRAM full" happens at the
//     same point;
//   - the normal sprite palette (256 entries; 16 palettes of 16 for 4bpp sprites)
//     and the 16 extended palettes of 256 colours (8bpp sprites);
//   - background tiles for each layer (4bpp) and the 16 x 16 background palette,
//     whose entry 0 is the backdrop colour;
//   - the image layers' tile pool (8bpp, allocated like the DS's) and the 16
//     extended background palettes.
// render() turns a DisplayState into two 256x192 images, following the 2D
// engine's rules (GBATEK): OAM order decides who is on top, x wraps at 512 and
// y at 256, and affine sprites are drawn backwards, from screen pixel to
// texture pixel, with the fx8 matrix (walkthrough: docs/learning/pc-host.html, section 2).
// Background layers and sprites are composed by priority (display_state.h).
// Engine effects (ScreenEffects, step 8a) as on the DS: mosaic when the layers
// read their pixels (screen-aligned blocks, BG1-3 and sprites), then the colour
// effect on the pixels whose top layer is a target, then master brightness on
// 6-bit intensities (docs/learning/transitions.html, section 2). A window mask (iris, wipe):
// per line two spans where only the backdrop shows and the colour effect applies.
//
// Keep this file free of SDL: platform.cpp puts the images in a window, and the
// PC tests compile this one file of platform/pc to check pixels (tools/test.mk).

#pragma once

#include "duality/core/memory/block_allocator.h"
#include "duality/platform/display_state.h"
#include "duality/platform/frame_safe_allocator.h"
#include "duality/platform/vram_write_queue.h"
#include "duality/platform/pc/ds_display/geometry_engine.h"
#include "duality/platform/pc/ds_display/rendering_engine.h"
#include "duality/platform/screen_plan.h"
#include "duality/platform/vram_recipe.h"

#include <cstdint>
#include <vector>

class DisplayEmulator
{
public:
    static constexpr int WIDTH = 256, HEIGHT = 192;
    static constexpr int TEXT_COLS = 32, TEXT_ROWS = 24; // drawText's grid

    // --- VRAM and palettes (the platform:: functions forward here) ----------------
    TileHandle reserve(Engine engine, int blocks); // invalid if there's no run
    void write(Engine engine, TileHandle tiles, const uint8_t *data, int bytes);
    TileHandle upload(Engine engine, const uint8_t *tiles, int width, int height, SpriteFormat format,
                      int frames = 1);
    void free(Engine engine, TileHandle tiles);
    void setPalette(Engine engine, int first, const uint16_t *colors, int count); // normal palette memory
    void setExtPalette(Engine engine, int palette, int first, const uint16_t *colors, int count);
    void setBackdrop(Engine engine, uint16_t color);
    int vramBytesUsed(Engine engine) const;
    // The allocators' books (the resource monitor's VRAM maps).
    const BlockAllocator<SPRITE_BLOCKS> &spriteVramAllocator(Engine engine) const { return screens_[int(engine)].blocks.books(); }
    const BlockAllocator<IMAGE_TILES> &imageTileAllocator(Engine engine) const { return screens_[int(engine)].imageBlocks.books(); }

    // --- The shown frame (G11, platform/frame_safe_allocator.h) ------------------------------
    // As the DS's present() does in VBlank: the queued rewrites of shown runs copied, the runs
    // freed during the frame released, and which blocks `state` shows remembered (a write into
    // them before the next commit is logged, once per run: a VRAM write path that skips the
    // books). Call before render().
    void commitFrame(const DisplayState &state);
    int queuedWrites(Engine engine) const { return screens_[int(engine)].writes.count(); }
    // An allocation found no room until the frees waiting for the frame were released: the DS
    // blanks the screen for the rest of the frame. The next render() draws it black.
    bool blanksNextFrame(Engine engine) const { return screens_[int(engine)].blankNext; }
    bool blanked(Engine engine) const { return screens_[int(engine)].blanked; } // the frame committed last

    // --- The screen plan (platform/screen_plan.h) and VRAM recipe (vram_recipe.h) --------
    // What each BG is for; the tile pool emptied and sized as the DS's layout gives it, the
    // bitmaps cleared. Panics, as the DS does, if the plan doesn't fit.
    void setPlan(Engine engine, const ScreenPlan &plan);
    const ScreenPlan &plan(Engine engine) const { return screens_[int(engine)].plan; }
    // The recipe: each engine's sprite memory emptied and sized as it gives (setPlan after).
    void setRecipe(const VramRecipe &recipe);
    const VramAssignment &vram() const { return vram_; }

    // --- Background layers -----------------------------------------------------------
    void uploadBgTiles(Engine engine, BgLayer layer, int first, const uint8_t *tiles, int count);
    void setBgPalette(Engine engine, int palette, int first, const uint16_t *colors, int count);

    // --- Image layers (BG2, BG3) -------------------------------------------------------
    int uploadImageTiles(Engine engine, const uint8_t *tiles, int count); // tiles nullptr: reserve only
    void writeImageTiles(Engine engine, int at, const uint8_t *tiles, int count);
    void freeImageTiles(Engine engine, int first);
    void setBgExtPalette(Engine engine, int palette, int first, const uint16_t *colors, int count);
    int imageTilesUsed(Engine engine) const; // including the blank tile 0

    // --- 3D memory (drawn from in 3D-6) ------------------------------------------------
    // As platform::writeTextureMemory / writeTexturePalette: panics, as the DS does, where the
    // recipe maps nothing.
    void writeTextureMemory(int32_t offset, const void *data, int32_t bytes);
    void writeTexturePalette(int32_t offset, const uint16_t *colors, int count);
    const std::vector<uint8_t> &textureMemory() const { return textureMemory_; }        // 512 KB
    const std::vector<uint16_t> &texturePalettes() const { return texturePalettes_; }   // 96 KB

    // --- The 3D geometry engine (geometry_engine.h) ---------------------------------------
    // Runs the frame's command list, as the DS does while the main engine's BG0 has the 3D role
    // (else the 3D engine is off and the list ignored). Call before render().
    // Then draws the swapped polygons (rendering_engine.h) into the picture render() shows as the
    // main engine's BG0, behind all 2D (THREE_D_PRIORITY), blended with the 2D layers behind it
    // where its alpha is below 31, as the DS does.
    // Dual-screen 3D (the recipe's CaptureBanks, docs/learning/3d.html section 6): the picture is threeD.picture's,
    // and kept as display capture keeps it (15-bit colour, alpha on or off). The main engine shows
    // its own live on its frames and its capture on the sub engine's (BG2); the sub engine's BG2
    // shows its capture. Render-to-texture (CaptureBanks::viewports): a SubViewport's picture (threeD.viewport)
    // goes into texture memory at its place in the ViewportCapture bank, and the main engine shows its capture.
    // (On the DS that bank isn't a texture on those frames; here the texture keeps its last picture.)
    // Multipass (CaptureBanks::multipass, threeD.half): the left half captured alone, the right half added
    // to it at 16/16 (column 128 of the left cleared first, as the DS's VBlank does); the main engine shows
    // the last whole picture, swapped in when a new left half starts.
    void runGeometry(const ThreeDState &threeD);
    const GeometryEngine &geometry() const { return geometry_; }
    const RenderingEngine &rendering() const { return rendering_; }

    // --- Drawing -------------------------------------------------------------------
    // One image per screen, WIDTH * HEIGHT pixels, 0xAARRGGBB.
    void render(const DisplayState &state, uint32_t *top, uint32_t *bottom) const;

    // The echo's VRAM loan (display_state.h, ScreenEffects::echo), as the DS makes it: while
    // the main engine's echo is on, its sprites may use only the first half of their VRAM.
    // Call before render() with the frame's echo; panics, as the DS does, if they don't fit.
    void updateEcho(int echo);

    // DS colour (5 bits per channel) -> 0xFFRRGGBB.
    static uint32_t toArgb(uint16_t color);

    // PC-only overlays (not DS behaviour): draws `text` into an image on the
    // 8x8 character grid, each character cell filled with `background` first.
    static void drawText(uint32_t *image, int row, int col, const char *text, uint32_t color,
                         uint32_t background);

private:
    struct ScreenMemory
    {
        std::vector<uint8_t> vram = std::vector<uint8_t>(SPRITE_VRAM_BYTES);
        FrameSafeAllocator<SPRITE_BLOCKS> blocks;
        uint16_t palette[256] = {};         // sprites: normal palette memory (4bpp)
        uint16_t extPalette[16][256] = {};  // sprites: extended palettes (8bpp)
        uint16_t bgPalette[256] = {}; // backgrounds: 16 palettes of 16; [0] is the backdrop
        std::vector<uint8_t> bgTiles[BG_LAYERS] = {std::vector<uint8_t>(BG_TILES * BG_TILE_BYTES),
                                                   std::vector<uint8_t>(BG_TILES * BG_TILE_BYTES)};
        // Image layers: the shared 8bpp tile pool (tile 0 blank, taken from the
        // start) and the extended background palettes.
        std::vector<uint8_t> imageTiles = std::vector<uint8_t>(IMAGE_TILES * IMAGE_TILE_BYTES);
        FrameSafeAllocator<IMAGE_TILES> imageBlocks;
        uint16_t bgExtPalette[16][256] = {};
        ScreenPlan plan = ScreenPlan::standard();
        // G11: rewrites of shown runs, copied at commitFrame; the next frame drawn black (an
        // allocation released the waiting frees); the blocks and tiles the committed frame shows,
        // and the runs already logged for a write into them.
        VramWriteQueue writes;
        bool blankNext = false, blanked = false; // blanked: the frame commitFrame took it to
        std::vector<bool> shownBlocks = std::vector<bool>(SPRITE_BLOCKS), shownTiles = std::vector<bool>(IMAGE_TILES);
        std::vector<bool> loggedBlocks = std::vector<bool>(SPRITE_BLOCKS), loggedTiles = std::vector<bool>(IMAGE_TILES);
        ScreenMemory()
        {
            imageBlocks.allocate(1);
            imageBlocks.presented();
        }
    };
    int allocateSprite(Engine engine, int blocks);
    void blankForFrame(Engine engine);
    // A write that goes to VRAM at once: logged when the committed frame shows those blocks.
    void checkUnshown(Engine engine, bool sprite, int first, int count);

    // While composing: each pixel's colour (out) and which layer put it there
    // (source, an fx_target bit), for the colour effect; and what the windows allow there
    // (allowed: a window_rule mask, the rule of the pixel's region).
    static constexpr uint8_t TRANSLUCENT = 0x40; // with OBJ: a translucent sprite's pixel
    // Alpha blending mixes a pixel with the one under it: each write keeps what it covers
    // (under, underSource). A sprite covering another's pixel keeps the layer under both, as
    // the hardware's one sprite layer does.
    struct RenderTarget
    {
        uint32_t *out;
        uint8_t *source;
        const uint8_t *mosaic; // block size per line (193 entries), 1: none
        uint32_t *under;
        uint8_t *underSource;
        const uint8_t *allowed;
        uint8_t *spriteAlpha; // a bitmap sprite's pixel: its own EVA (alpha + 1); else 0
        void write(int i, uint32_t colour, uint8_t bit, uint8_t eva = 0) const
        {
            if (!(allowed[i] & bit & 0x1F)) // the region's window doesn't show this layer
                return;
            if (!(bit & fx_target::OBJ) || !(source[i] & fx_target::OBJ))
            {
                under[i] = out[i];
                underSource[i] = source[i];
            }
            out[i] = colour;
            source[i] = bit;
            spriteAlpha[i] = eva;
        }
    };
    void renderScreen(const ScreenState &state, const ScreenMemory &memory, uint32_t *out, bool main) const;
    // `lines` (the line table, or none): the text layer's scroll and the image layers'
    // placement per line; without one, the constant registers (the slide's scroll, images[]).
    void drawBg(const BgMap &map, const ScreenMemory &memory, int layer, const RenderTarget &t,
                const LineTable *lines = nullptr, int scrollX = 0, int scrollY = 0) const;
    void drawImage(const ImageLayerState &layer, const ScreenMemory &memory, int index, const RenderTarget &t,
                   const LineTable *lines) const;
    // A Bitmap layer: the same placement as an Image layer's, over 256 x 256 pixels.
    void drawBitmap(const ImageLayerState &layer, const ScreenMemory &memory, int index, const RenderTarget &t,
                    const LineTable *lines) const;
    // The 3D picture as BG0: alpha 0 transparent, below 31 translucent (blended at its own alpha).
    // The live 3D picture on BG0, each line moved by its BG0HOFS (the line table's, else 0).
    void drawThreeD(const RenderTarget &t, const LineTable *lines) const;
    void captureHalf(ScreenHalf half, const ThreeDPixel *picture); // multipass (runGeometry)
    void drawCapture(const std::vector<uint16_t> &capture, const RenderTarget &t) const; // dual-screen 3D's BG2
    void drawSprite(const OamEntry &e, const AffineMatrix *m, const ScreenMemory &memory, const RenderTarget &t,
                    bool *covered) const;
    static void applyEffects(const ScreenEffects &e, const LineState *registers, const uint8_t *source,
                             const uint8_t *spriteAlpha, uint32_t *out, const uint32_t *under,
                             const uint8_t *underSource, const uint8_t *allowed, uint16_t *echo);

    ScreenMemory screens_[ENGINE_COUNT];
    VramAssignment vram_ = assignVram(VramRecipe::twoD());
    // The echo: the last picture the main engine showed (the DS's capture bank), in rgb15, before
    // master brightness (capture takes the picture before it).
    mutable std::vector<uint16_t> echoPicture_ = std::vector<uint16_t>(WIDTH * HEIGHT, 0);
    bool echoOn_ = false;
    GeometryEngine geometry_;
    RenderingEngine rendering_;
    bool threeDShown_ = false; // the 3D engine ran this frame: BG0 shows rendering_'s picture
    int threeDPriority_ = THREE_D_PRIORITY; // BG0's priority with it (ThreeDState::priority)
    // Dual-screen 3D: whose picture the 3D engine drew this frame, and each engine's last one as
    // display capture wrote it into its bank (rgb15, bit 15: alpha above 0).
    Engine threeDPicture_ = Engine::Main;
    bool mainLive_ = true; // the main engine shows the 3D live (else its capture: another picture is drawn)
    std::vector<uint16_t> captures_[ENGINE_COUNT] = {std::vector<uint16_t>(WIDTH * HEIGHT, 0),
                                                     std::vector<uint16_t>(WIDTH * HEIGHT, 0)};
    // The sub engine's bank before this frame's capture: what its screen shows on its own frames
    // (the DMA copies each line before the capture reaches it).
    std::vector<uint16_t> previousSubCapture_ = std::vector<uint16_t>(WIDTH * HEIGHT, 0);
    // Multipass: the bank the pair being drawn is captured into (captures_[Main] is the one shown).
    std::vector<uint16_t> multipassCapture_ = std::vector<uint16_t>(WIDTH * HEIGHT, 0);
    std::vector<uint8_t> textureMemory_ = std::vector<uint8_t>(512 * 1024);
    std::vector<uint16_t> texturePalettes_ = std::vector<uint16_t>(96 * 1024 / 2);
};
