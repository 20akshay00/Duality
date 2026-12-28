#include "duality/platform/pc/ds_display/display_emulator.h"

#include "duality/platform/three_d/geometry_list.h"

#include "duality/core/assert.h"
#include "duality/core/debug.h"

#include <algorithm>
#include <cstring>

namespace {
// Public-domain 8x8 font (third_party/font8x8): defines font8x8_basic[128][8].
// Included inside an anonymous namespace so the table is private to this file.
// It's C: values like 0xFF in a `char` table are "narrowing" in C++, so that
// check is relaxed for this one include (the vendored file stays unmodified).
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnarrowing"
#include "third_party/font8x8/font8x8_basic.h"
#pragma GCC diagnostic pop
} // namespace

uint32_t DisplayEmulator::toArgb(uint16_t color)
{
    // 5-bit channels -> 8 bits: repeat the top bits in the bottom (31 -> 255, 0 -> 0).
    auto expand = [](uint32_t c) { return (c << 3) | (c >> 2); };
    uint32_t r = expand(color & 31), g = expand((color >> 5) & 31), b = expand((color >> 10) & 31);
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

// --- VRAM -----------------------------------------------------------------------------

TileHandle DisplayEmulator::upload(Engine screen, const uint8_t *tiles, int width, int height,
                                    SpriteFormat format, int frames)
{
    ScreenMemory &m = screens_[int(screen)];
    const int blocks = spriteBlocks(width, height, format), bytes = spriteBytes(width, height, format);
    const int first = allocateSprite(screen, blocks * frames);
    if (first < 0)
        DL_PANIC("sprite VRAM full (%s screen): can't fit %d frame%s of %dx%d (%d of %d KB in use)",
                 screen == Engine::Main ? "top" : "bottom", frames, frames == 1 ? "" : "s", width, height,
                 m.blocks.used() * SPRITE_BLOCK_BYTES / 1024, m.blocks.limit() * SPRITE_BLOCK_BYTES / 1024);
    checkUnshown(screen, true, first, blocks * frames);
    for (int f = 0; f < frames; f++) // each frame starts on a block of its own
        std::memcpy(m.vram.data() + size_t(first + f * blocks) * SPRITE_BLOCK_BYTES, tiles + size_t(f) * size_t(bytes),
                    size_t(bytes));
    return TileHandle{first};
}

// G11: as the DS's platform.cpp. An allocation that had to release the frees waiting for the
// frame blanks the screen; a write into a run the shown frame uses waits for commitFrame.
int DisplayEmulator::allocateSprite(Engine screen, int blocks)
{
    ScreenMemory &m = screens_[int(screen)];
    bool released = false;
    const int first = m.blocks.allocate(blocks, &released);
    if (released)
        blankForFrame(screen);
    return first;
}

void DisplayEmulator::blankForFrame(Engine screen)
{
    ScreenMemory &m = screens_[int(screen)];
    if (!m.blankNext)
        debug::log("VRAM: %s screen blanked for a frame (the frame's new art didn't fit beside the art it replaced)",
                   screen == Engine::Main ? "top" : "bottom");
    m.blankNext = true;
}

TileHandle DisplayEmulator::reserve(Engine screen, int blocks) { return TileHandle{allocateSprite(screen, blocks)}; }

void DisplayEmulator::write(Engine screen, TileHandle tiles, const uint8_t *data, int bytes)
{
    ScreenMemory &m = screens_[int(screen)];
    uint8_t *to = m.vram.data() + size_t(tiles.value) * SPRITE_BLOCK_BYTES;
    if (!m.blocks.isFresh(tiles.value))
    {
        const bool queued = m.writes.add(to, data, uint32_t(bytes));
        DL_ASSERT(queued, "VRAM: more than %d in-place art changes in one frame (%s screen)", VramWriteQueue::CAPACITY,
                  screen == Engine::Main ? "top" : "bottom");
        return;
    }
    checkUnshown(screen, true, tiles.value, (bytes + SPRITE_BLOCK_BYTES - 1) / SPRITE_BLOCK_BYTES);
    std::memcpy(to, data, size_t(bytes));
}

void DisplayEmulator::free(Engine screen, TileHandle tiles)
{
    ScreenMemory &m = screens_[int(screen)];
    const int length = tiles.value >= 0 && tiles.value < SPRITE_BLOCKS ? m.blocks.runLength(tiles.value) : 0;
    const bool freed = m.blocks.free(tiles.value);
    DL_ASSERT(freed, "freeTiles: not an allocated block");
    const uint8_t *start = m.vram.data() + size_t(tiles.value) * SPRITE_BLOCK_BYTES;
    m.writes.dropInside(start, start + size_t(length) * SPRITE_BLOCK_BYTES);
}

int DisplayEmulator::vramBytesUsed(Engine screen) const
{
    return screens_[int(screen)].blocks.used() * SPRITE_BLOCK_BYTES;
}

void DisplayEmulator::setPalette(Engine screen, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 256; i++)
        screens_[int(screen)].palette[first + i] = colors[i];
}

void DisplayEmulator::setExtPalette(Engine screen, int palette, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 256; i++)
        screens_[int(screen)].extPalette[palette][first + i] = colors[i];
}

void DisplayEmulator::setBackdrop(Engine screen, uint16_t color) { screens_[int(screen)].bgPalette[0] = color; }

// --- Background layers -------------------------------------------------------------------

void DisplayEmulator::uploadBgTiles(Engine screen, BgLayer layer, int first, const uint8_t *tiles, int count)
{
    DL_ASSERT(first >= 0 && first + count <= BG_TILES, "uploadBgTiles: tiles %d..%d out of range", first,
              first + count - 1);
    std::memcpy(screens_[int(screen)].bgTiles[int(layer)].data() + size_t(first) * BG_TILE_BYTES, tiles,
                size_t(count) * BG_TILE_BYTES);
}

void DisplayEmulator::setBgPalette(Engine screen, int palette, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 16; i++)
        screens_[int(screen)].bgPalette[palette * 16 + first + i] = colors[i];
}

// --- Image layers ----------------------------------------------------------------------------

void DisplayEmulator::setPlan(Engine screen, const ScreenPlan &plan)
{
    const VramLayout layout = layoutVram(plan, vram_.engines[int(screen)]);
    if (!layout.ok())
        DL_PANIC("screen plan (%s engine): %s", screen == Engine::Main ? "main" : "sub", layout.problem);
    ScreenMemory &m = screens_[int(screen)];
    m.plan = plan;
    m.imageBlocks = FrameSafeAllocator<IMAGE_TILES>{};
    m.imageBlocks.setLimit(layout.poolTiles);
    if (layout.poolTiles > 0)
        m.imageBlocks.allocate(1); // tile 0: blank
    m.imageBlocks.presented();
    m.writes.clear(); // (a plan change lays the memory out anew: its owners upload again)
    std::fill(m.imageTiles.begin(), m.imageTiles.end(), uint8_t(0));
    for (std::vector<uint8_t> &t : m.bgTiles)
        std::fill(t.begin(), t.end(), uint8_t(0));
}

int DisplayEmulator::uploadImageTiles(Engine screen, const uint8_t *tiles, int count)
{
    ScreenMemory &m = screens_[int(screen)];
    bool released = false;
    const int first = m.imageBlocks.allocate(count, &released);
    if (released)
        blankForFrame(screen);
    if (first < 0)
        DL_PANIC("image tiles full (%s screen): can't fit %d tiles (%d of %d in use)",
                 screen == Engine::Main ? "top" : "bottom", count, m.imageBlocks.used(), IMAGE_TILES);
    if (tiles)
        writeImageTiles(screen, first, tiles, count);
    return first;
}

void DisplayEmulator::writeImageTiles(Engine screen, int at, const uint8_t *tiles, int count)
{
    ScreenMemory &m = screens_[int(screen)];
    uint8_t *to = m.imageTiles.data() + size_t(at) * IMAGE_TILE_BYTES;
    if (!m.imageBlocks.isFresh(at))
    {
        const bool queued = m.writes.add(to, tiles, uint32_t(count) * IMAGE_TILE_BYTES);
        DL_ASSERT(queued, "VRAM: more than %d in-place art changes in one frame (%s screen)", VramWriteQueue::CAPACITY,
                  screen == Engine::Main ? "top" : "bottom");
        return;
    }
    checkUnshown(screen, false, at, count);
    std::memcpy(to, tiles, size_t(count) * IMAGE_TILE_BYTES);
}

void DisplayEmulator::freeImageTiles(Engine screen, int first)
{
    ScreenMemory &m = screens_[int(screen)];
    const int length = first > 0 && first < IMAGE_TILES ? m.imageBlocks.runLength(first) : 0;
    const bool freed = first > 0 && m.imageBlocks.free(first);
    DL_ASSERT(freed, "freeImageTiles: not an allocated run");
    const uint8_t *start = m.imageTiles.data() + size_t(first) * IMAGE_TILE_BYTES;
    m.writes.dropInside(start, start + size_t(length) * IMAGE_TILE_BYTES);
}

void DisplayEmulator::setBgExtPalette(Engine screen, int palette, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 256; i++)
        screens_[int(screen)].bgExtPalette[palette & 15][first + i] = colors[i];
}

int DisplayEmulator::imageTilesUsed(Engine screen) const { return screens_[int(screen)].imageBlocks.used(); }

// --- The shown frame (G11) -------------------------------------------------------------------

void DisplayEmulator::commitFrame(const DisplayState &state)
{
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        ScreenMemory &m = screens_[s];
        m.blanked = m.blankNext; // drawn black once (render)
        m.blankNext = false;
        m.writes.copyWithin(UINT32_MAX, [](uint8_t *to, const uint8_t *from, uint32_t n) { std::memcpy(to, from, n); });
        m.blocks.presented();
        m.imageBlocks.presented();
        const ScreenState &screen = state.screens[s];
        std::fill(m.shownBlocks.begin(), m.shownBlocks.end(), false);
        for (int i = 0; i < screen.spriteCount; i++)
        {
            const OamEntry &e = screen.sprites[i];
            const int first = e.tiles.value, n = spriteBlocks(e.width, e.height, e.format);
            for (int b = std::max(first, 0); b < first + n && b < SPRITE_BLOCKS; b++)
                m.shownBlocks[size_t(b)] = true;
        }
        std::fill(m.shownTiles.begin(), m.shownTiles.end(), false);
        for (int layer = 0; layer < IMAGE_LAYERS; layer++)
        {
            const ImageMap &map = screen[ImageLayer(layer)];
            for (int row = 0; row < IMAGE_MAP_CELLS; row++) // an unturned window may sit on any rows (a ring)
                for (int col = 0; col < IMAGE_MAP_CELLS; col++)
                    m.shownTiles[size_t(map.cells[row][col] & 0x3FF)] = true; // a map entry's tile number
        }
    }
}

void DisplayEmulator::checkUnshown(Engine screen, bool sprite, int first, int count)
{
    ScreenMemory &m = screens_[int(screen)];
    std::vector<bool> &shown = sprite ? m.shownBlocks : m.shownTiles, &logged = sprite ? m.loggedBlocks : m.loggedTiles;
    if (m.blankNext || first < 0 || size_t(first) >= shown.size() || logged[size_t(first)])
        return; // (a blanked screen shows nothing)
    for (int b = first; b < first + count && size_t(b) < shown.size(); b++)
        if (shown[size_t(b)])
        {
            logged[size_t(first)] = true;
            debug::log("VRAM: %s %d-%d written while the %s screen shows them (a write that skips the books, G11)",
                       sprite ? "sprite blocks" : "image tiles", first, first + count - 1,
                       screen == Engine::Main ? "top" : "bottom");
            return;
        }
}

// --- Drawing -------------------------------------------------------------------------------

void DisplayEmulator::render(const DisplayState &state, uint32_t *top, uint32_t *bottom) const
{
    renderScreen(state[Engine::Main], screens_[0], top, true);
    renderScreen(state[Engine::Sub], screens_[1], bottom, false);
    uint32_t *pictures[ENGINE_COUNT] = {top, bottom};
    for (int s = 0; s < ENGINE_COUNT; s++)
        if (screens_[s].blanked) // G11: the DS blanks the rest of the frame
            std::fill(pictures[s], pictures[s] + WIDTH * HEIGHT, 0xFF000000u);
}

void DisplayEmulator::setRecipe(const VramRecipe &recipe)
{
    // The echo borrows a bank: a recipe change comes with a scene change, whose old scene's effects
    // are already reset, but the echo itself ends at the next present. End it now, as the DS does.
    updateEcho(0);
    char why[160];
    if (recipeProblem(recipe, why, int(sizeof why)))
        DL_PANIC("VRAM recipe: %s", why);
    vram_ = assignVram(recipe);
    threeDPicture_ = Engine::Main;
    mainLive_ = true;
    std::fill(previousSubCapture_.begin(), previousSubCapture_.end(), uint16_t(0));
    std::fill(multipassCapture_.begin(), multipassCapture_.end(), uint16_t(0));
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        std::fill(captures_[s].begin(), captures_[s].end(), uint16_t(0)); // the DS clears both banks
        screens_[s].blocks = FrameSafeAllocator<SPRITE_BLOCKS>{};
        screens_[s].writes.clear(); // the sprites' owners upload again
        screens_[s].blocks.setLimit(vram_.engines[s].spriteBytes / SPRITE_BLOCK_BYTES);
    }
}

void DisplayEmulator::writeTextureMemory(int32_t offset, const void *data, int32_t bytes)
{
    constexpr int32_t SLOT = 128 * 1024;
    for (int32_t at = offset; at < offset + bytes; at += SLOT - at % SLOT)
        if (at < 0 || at >= 4 * SLOT || !((vram_.textureSlots >> (at / SLOT)) & 1))
            DL_PANIC("3D texture memory: no bank holds byte %d (the VRAM recipe maps slots 0x%x)", int(at),
                     unsigned(vram_.textureSlots));
    std::memcpy(textureMemory_.data() + offset, data, size_t(bytes));
}

void DisplayEmulator::writeTexturePalette(int32_t offset, const uint16_t *colors, int count)
{
    if (offset < 0 || offset + count * 2 > vram_.texturePaletteBytes)
        DL_PANIC("3D texture palettes: bytes %d..%d are past the %d the VRAM recipe maps", int(offset),
                 int(offset + count * 2 - 1), vram_.texturePaletteBytes);
    std::memcpy(texturePalettes_.data() + offset / 2, colors, size_t(count) * 2);
}

namespace {
// Display capture of the 3D alone: the 6-bit channels cut to 5, alpha kept as one bit (a translucent
// pixel is captured opaque, unblended).
uint16_t capturedPixel(const ThreeDPixel &p)
{
    return uint16_t((p.r >> 1) | (p.g >> 1) << 5 | (p.b >> 1) << 10 | (p.alpha > 0 ? 0x8000 : 0));
}
} // namespace

void DisplayEmulator::runGeometry(const ThreeDState &threeD)
{
    threeDShown_ = screens_[int(Engine::Main)].plan.roles[0] == LayerRole::ThreeD;
    threeDPriority_ = threeD.priority & 3;
    if (!threeDShown_)
        return;
    if (threeD.geometry)
        geometry_.run(*threeD.geometry);
    rendering_.render(geometry_.polygons(), threeD, textureMemory_.data(), texturePalettes_.data());
    if (vram_.capture.mainBank < 0)
        return;
    // Display capture of the 3D alone: the 6-bit channels cut to 5, alpha kept as one bit (a
    // translucent pixel is captured opaque, unblended).
    const ThreeDPixel *picture = rendering_.picture();
    const auto captured = capturedPixel;
    if (vram_.capture.multipass() && threeD.half != ScreenHalf::Whole) // (the editor's preview draws it whole, live)
    {
        mainLive_ = false;
        captureHalf(threeD.half, picture);
        return;
    }
    mainLive_ = threeD.viewport < 0 && threeD.picture == Engine::Main;
    if (threeD.viewport >= 0) // a SubViewport's: the top left square into its place in the ViewportCapture bank
    {
        if (!vram_.capture.viewports() || threeD.viewport >= VIEWPORT_COUNT)
            return;
        uint8_t *bytes = textureMemory_.data() + vram_.capture.viewportSlot * 128 * 1024 + threeD.viewport * VIEWPORT_BYTES;
        for (int y = 0; y < VIEWPORT_SIZE; y++)
            for (int x = 0; x < VIEWPORT_SIZE; x++)
            {
                const uint16_t c = captured(picture[y * WIDTH + x]);
                bytes[(y * VIEWPORT_SIZE + x) * 2] = uint8_t(c & 0xFF);
                bytes[(y * VIEWPORT_SIZE + x) * 2 + 1] = uint8_t(c >> 8);
            }
        return;
    }
    threeDPicture_ = threeD.picture;
    if (threeD.picture == Engine::Sub) // the sub engine shows the bank's old lines while they are captured
        previousSubCapture_ = captures_[int(Engine::Sub)];
    std::vector<uint16_t> &capture = captures_[int(threeD.picture)];
    for (int i = 0; i < WIDTH * HEIGHT; i++)
        capture[i] = captured(picture[i]);
}

void DisplayEmulator::captureHalf(ScreenHalf half, const ThreeDPixel *picture)
{
    std::vector<uint16_t> &bank = multipassCapture_;
    if (half == ScreenHalf::Left) // a new pair: the last one's picture is shown; capture A alone (DCAP mode A)
    {
        std::swap(captures_[int(Engine::Main)], bank);
        for (int i = 0; i < WIDTH * HEIGHT; i++)
            bank[i] = capturedPixel(picture[i]);
        return;
    }
    if (half != ScreenHalf::Right)
        return;
    for (int y = 0; y < HEIGHT; y++) // the DS's left pass drew x = 128 too (cleared in VBlank)
        bank[y * WIDTH + 128] = 0;
    // DCAP blend at EVA = EVB = 16: each 5-bit channel the sum, capped at 31; alpha set if either has it.
    for (int i = 0; i < WIDTH * HEIGHT; i++)
    {
        const uint16_t a = capturedPixel(picture[i]), b = bank[i];
        uint16_t out = uint16_t((a | b) & 0x8000);
        for (int shift : {0, 5, 10})
            out = uint16_t(out | std::min(31, ((a >> shift) & 31) + ((b >> shift) & 31)) << shift);
        bank[i] = out;
    }
}

void DisplayEmulator::drawCapture(const std::vector<uint16_t> &capture, const RenderTarget &t) const
{
    for (int i = 0; i < WIDTH * HEIGHT; i++)
        if (capture[i] & 0x8000)
            t.write(i, toArgb(uint16_t(capture[i] & 0x7FFF)), fx_target::BG2);
}

// BG0HOFS moves the picture as if it were 512 pixels wide, its right half transparent: it doesn't wrap
// (melonDS draws it so; to be confirmed on the DSi).
void DisplayEmulator::drawThreeD(const RenderTarget &t, const LineTable *lines) const
{
    const ThreeDPixel *picture = rendering_.picture();
    for (int i = 0; i < WIDTH * HEIGHT; i++)
    {
        const int y = i / WIDTH;
        const int x = (i % WIDTH + (lines ? lines->lines[y].threeDScrollX : 0)) & 0x1FF;
        if (x >= WIDTH)
            continue;
        const ThreeDPixel &p = picture[y * WIDTH + x];
        if (p.alpha == 0)
            continue;
        // 6-bit channels to the 2D engine's 5 (it blends in 5 bits here).
        const uint32_t colour = toArgb(uint16_t((p.r >> 1) | (p.g >> 1) << 5 | (p.b >> 1) << 10));
        if (p.alpha == 31)
            t.write(i, colour, fx_target::BG0);
        else // like a bitmap sprite: blended with a second target at its own alpha, (a + 1) / 2 sixteenths
            t.write(i, colour, fx_target::BG0 | TRANSLUCENT, uint8_t((p.alpha + 1) / 2));
    }
}

void DisplayEmulator::updateEcho(int echo)
{
    if ((echo > 0) == echoOn_)
        return;
    echoOn_ = echo > 0;
    if (!vram_.echo.possible())
        DL_PANIC("echo: the VRAM recipe has no bank to spare for it (the 2D and 3DEcho recipes have)");
    std::fill(echoPicture_.begin(), echoPicture_.end(), uint16_t(0)); // the DS clears the capture bank
    if (vram_.echo.standInBank < 0) // a spare bank: no sprites to move
        return;
    FrameSafeAllocator<SPRITE_BLOCKS> &blocks = screens_[int(Engine::Main)].blocks;
    const int limit = vram_.engines[int(Engine::Main)].spriteBytes / SPRITE_BLOCK_BYTES;
    if (!echoOn_)
    {
        blocks.setLimit(limit);
        return;
    }
    if (!blocks.setLimit(limit / 2))
        DL_PANIC("echo: the main engine's sprites use more than %d KB of VRAM (the echo lends half of it)",
                 limit / 2 * SPRITE_BLOCK_BYTES / 1024);
}

void DisplayEmulator::renderScreen(const ScreenState &state, const ScreenMemory &memory, uint32_t *out,
                                   bool main) const
{
    // Each line's registers, as the DS has them while drawing it: the line table's, or the
    // frame's (display_state.h, lineRegisters). Window rules, mosaic and blending come from here.
    static LineState registers[HEIGHT];
    for (int y = 0; y < HEIGHT; y++)
        registers[y] = lineRegisters(state, y);

    // 1. Backdrop: palette entry 0, or the line table's colour per line.
    static uint8_t source[WIDTH * HEIGHT], underSource[WIDTH * HEIGHT], allowed[WIDTH * HEIGHT];
    static uint8_t spriteAlpha[WIDTH * HEIGHT];
    static uint32_t under[WIDTH * HEIGHT];
    const bool gradient = state.lines && state.lines->hasBackdrop;
    for (int y = 0; y < HEIGHT; y++)
    {
        const uint32_t backdrop = toArgb(gradient ? state.lines->backdrop[y] : memory.bgPalette[0]);
        for (int i = y * WIDTH; i < (y + 1) * WIDTH; i++)
        {
            out[i] = under[i] = backdrop;
            source[i] = underSource[i] = fx_target::BACKDROP;
            spriteAlpha[i] = 0;
        }
    }
    // Mosaic: block sizes per line (MOSAIC), for the layers in the frame's bits and the marked
    // sprites (or all).
    const MosaicSizes mosaic = mosaicSizes(state.effects);
    static uint8_t ones[HEIGHT + 1], layerSizes[HEIGHT + 1], spriteSizes[HEIGHT + 1];
    for (int y = 0; y <= HEIGHT; y++)
    {
        const uint16_t m = registers[y < HEIGHT ? y : 0].mosaic;
        ones[y] = 1;
        layerSizes[y] = uint8_t((m & 15) + 1);
        spriteSizes[y] = uint8_t(((m >> 8) & 15) + 1);
    }
    auto spriteMosaic = [&](const OamEntry &e) -> const uint8_t * {
        return e.mosaic || mosaic.allSprites ? spriteSizes : ones;
    };

    // The windows: each pixel's region (window 0, then 1, then the object window, else
    // outside) and that region's rule. Their edges are in the line table; the object
    // window is the opaque pixels of the sprites drawn as windows, which show nothing else.
    const WindowState &w = state.windows;
    static bool objectWindow[WIDTH * HEIGHT];
    std::fill(objectWindow, objectWindow + WIDTH * HEIGHT, false);
    if (w.enabled[int(Window::Object)])
    {
        static uint32_t scratch[WIDTH * HEIGHT];
        static uint8_t scratchSource[WIDTH * HEIGHT], scratchUnderSource[WIDTH * HEIGHT], all[WIDTH * HEIGHT];
        static uint32_t scratchUnder[WIDTH * HEIGHT];
        static uint8_t scratchAlpha[WIDTH * HEIGHT];
        std::fill(all, all + WIDTH * HEIGHT, window_rule::ALL);
        std::fill(scratchSource, scratchSource + WIDTH * HEIGHT, uint8_t(0));
        RenderTarget shape{scratch, scratchSource, ones, scratchUnder, scratchUnderSource, all, scratchAlpha};
        bool covered[WIDTH * HEIGHT] = {};
        for (int i = 0; i < state.spriteCount; i++)
        {
            const OamEntry &e = state.sprites[i];
            if (!e.window)
                continue;
            const AffineMatrix *m = e.matrix >= 0 && e.matrix < state.matrixCount ? &state.matrices[e.matrix] : nullptr;
            OamEntry drawn = e;
            drawn.window = false;
            shape.mosaic = spriteMosaic(e);
            drawSprite(drawn, m, memory, shape, covered);
        }
        for (int i = 0; i < WIDTH * HEIGHT; i++)
            objectWindow[i] = (scratchSource[i] & fx_target::OBJ) != 0;
    }
    for (int y = 0; y < HEIGHT; y++)
    {
        // Which windows are on is the frame's (DISPCNT); their edges and rules are the line's.
        const LineState &line = registers[y];
        const uint8_t inside0 = line.windowIn & 0x3F, inside1 = (line.windowIn >> 8) & 0x3F;
        const uint8_t outside = line.windowOut & 0x3F, insideObject = (line.windowOut >> 8) & 0x3F;
        for (int x = 0; x < WIDTH; x++)
        {
            uint8_t rule = window_rule::ALL;
            if (w.any())
            {
                if (w.enabled[0] && inMaskSpan(line.window0, x))
                    rule = inside0;
                else if (w.enabled[1] && inMaskSpan(line.window1, x))
                    rule = inside1;
                else if (w.enabled[2] && objectWindow[y * WIDTH + x])
                    rule = insideObject;
                else
                    rule = outside;
            }
            allowed[y * WIDTH + x] = rule;
        }
    }
    const RenderTarget target{out, source, ones, under, underSource, allowed, spriteAlpha};

    // 2. Back to front, by priority (3 is the back). Within a priority: layers
    //    first, the higher-numbered behind; then that priority's sprites, which
    //    are in front of layers of the same priority. (The hardware picks each
    //    pixel's sprite by OAM index first; the renderer keeps front priorities
    //    at lower indices, so drawing level by level gives the same picture.)
    for (int priority = 3; priority >= 0; priority--)
    {
        for (int layer = IMAGE_LAYERS - 1; layer >= 0; layer--) // BG3, BG2
            if (IMAGE_PRIORITY[layer] == priority)
            {
                RenderTarget t = target;
                t.mosaic = mosaic.layerBits & (fx_target::BG2 << layer) ? layerSizes : ones;
                const LayerRole role = memory.plan.roles[2 + layer];
                if (role == LayerRole::Image)
                    drawImage(state.images[layer], memory, layer, t, state.lines);
                else if (role == LayerRole::Bitmap || role == LayerRole::Camera)
                    drawBitmap(state.images[layer], memory, layer, t, state.lines);
            }
        for (int layer = BG_LAYERS - 1; layer >= 0; layer--) // BG1, BG0 (the debug text: no mosaic)
            if (BG_PRIORITY[layer] == priority &&
                (memory.plan.roles[layer] == LayerRole::Debug || memory.plan.roles[layer] == LayerRole::Labels))
            {
                // The text layer follows a slide (its scroll registers, or the line table's); the
                // debug text stays.
                RenderTarget t = target;
                t.mosaic = layer == int(BgLayer::Labels) && (mosaic.layerBits & fx_target::BG1) ? layerSizes : ones;
                if (layer == int(BgLayer::Labels))
                    drawBg(state.bg[layer], memory, layer, t, state.lines, -state.effects.slideX, -state.effects.slideY);
                else
                    drawBg(state.bg[layer], memory, layer, t);
            }
        if (threeDShown_ && priority == threeDPriority_)
        {
            const bool dual = vram_.capture.dualScreen(), capturing = vram_.capture.mainBank >= 0;
            if (main && memory.plan.roles[0] == LayerRole::ThreeD && (!capturing || mainLive_))
                drawThreeD(target, state.lines); // BG0: in front of the image layers at its priority
            else if (capturing && main)
                drawCapture(captures_[int(Engine::Main)], target); // BG2: the main engine's last picture
            else if (dual && memory.plan.roles[2] == LayerRole::ThreeD) // BG2: line by line from its capture,
                drawCapture(threeDPicture_ == Engine::Sub ? previousSubCapture_ : captures_[int(Engine::Sub)], target);
        }
        {
            // Front to back: sprite 0 is on top, so each pixel keeps the first
            // sprite that covers it.
            bool covered[WIDTH * HEIGHT] = {};
            for (int i = 0; i < state.spriteCount; i++)
            {
                const OamEntry &e = state.sprites[i];
                if (e.priority != priority || e.window) // window shapes aren't drawn
                    continue;
                const AffineMatrix *m =
                    e.matrix >= 0 && e.matrix < state.matrixCount ? &state.matrices[e.matrix] : nullptr;
                RenderTarget t = target;
                t.mosaic = spriteMosaic(e);
                drawSprite(e, m, memory, t, covered);
            }
        }
    }

    // 3. Colour effect and master brightness (the effect where the windows allow it).
    applyEffects(state.effects, registers, source, spriteAlpha, out, under, underSource, allowed,
                 main && state.effects.echo > 0 ? echoPicture_.data() : nullptr);
}

void DisplayEmulator::applyEffects(const ScreenEffects &e, const LineState *registers, const uint8_t *source,
                                   const uint8_t *spriteAlpha, uint32_t *out, const uint32_t *under,
                                   const uint8_t *underSource, const uint8_t *allowed, uint16_t *echo)
{
    const int echoNew = 16 - std::min(int(e.echo), 15), echoOld = 16 - echoNew;
    const int bright = std::clamp(int(e.brightness), -MAX_BRIGHTNESS, MAX_BRIGHTNESS);
    for (int i = 0; i < WIDTH * HEIGHT; i++)
    {
        // The line's blending registers (BLDCNT, BLDALPHA, BLDY): one mode per line.
        const LineState &r = registers[i / WIDTH];
        const int mode = (r.blendControl >> BLEND_MODE_SHIFT) & 3;
        const uint8_t first = r.blendControl & 0x3F, SECOND = (r.blendControl >> 8) & 0x3F;
        const int level = std::min(int(r.blendFade & 31), MAX_EFFECT_LEVEL);
        const bool colorEffect = mode >= 2 && first != 0 && level > 0;
        const bool alphaLayers = mode == 1 && first != 0;
        const int eva = std::min(int(r.blendAlpha & 31), 16), evb = std::min(int((r.blendAlpha >> 8) & 31), 16);
        const uint8_t alphaTargets = alphaLayers ? first : 0;
        // Back to 5-bit channels (toArgb repeats the top bits, so >> 3 is exact).
        int c[3] = {int(out[i] >> 19) & 31, int(out[i] >> 11) & 31, int(out[i] >> 3) & 31};
        const bool effectHere = (allowed[i] & window_rule::EFFECTS) != 0;
        const uint8_t layer = source[i] & 0x3F, below = underSource[i] & 0x3F;
        // Alpha: a translucent sprite (any mode), or a translucent layer (alpha mode), over a
        // second target: min(31, (A * EVA + B * EVB) / 16). It replaces the brighten / darken.
        const bool blend = effectHere && (below & SECOND) &&
                           ((source[i] & TRANSLUCENT) || (alphaLayers && (layer & alphaTargets)));
        if (blend)
        {
            // A bitmap sprite blends at its own alpha, everything else at the screen's.
            const int a = spriteAlpha[i] ? spriteAlpha[i] : eva, b16 = spriteAlpha[i] ? 16 - spriteAlpha[i] : evb;
            const int b[3] = {int(under[i] >> 19) & 31, int(under[i] >> 11) & 31, int(under[i] >> 3) & 31};
            for (int k = 0; k < 3; k++)
                c[k] = std::min(31, (c[k] * a + b[k] * b16) >> 4);
        }
        else if (colorEffect && effectHere && (first & layer))
            for (int &v : c) // BLDY: I + (31 - I) * EVY / 16, or I - I * EVY / 16
                v = mode == 2 ? v + (((31 - v) * level) >> 4) : v - ((v * level) >> 4);
        if (echo) // display capture: blended with the last picture, which the screen shows and keeps
        {
            const int old[3] = {echo[i] & 31, (echo[i] >> 5) & 31, (echo[i] >> 10) & 31};
            for (int k = 0; k < 3; k++)
                c[k] = std::min(31, (c[k] * echoNew + old[k] * echoOld) >> 4);
            echo[i] = uint16_t(c[0] | (c[1] << 5) | (c[2] << 10));
        }
        if (bright == 0)
        {
            out[i] = toArgb(uint16_t(c[0] | (c[1] << 5) | (c[2] << 10))); // rgb15: red in the low bits
            continue;
        }
        // MASTER_BRIGHT works on 6-bit intensities: up I + (63 - I) * f / 16, down I - I * f / 16.
        uint32_t argb = 0xFF000000u;
        for (int k = 0; k < 3; k++) // c[0] red, c[1] green, c[2] blue
        {
            int v = c[k] << 1;
            v = bright > 0 ? v + (((63 - v) * bright) >> 4) : v - ((v * -bright) >> 4);
            argb |= uint32_t((v << 2) | (v >> 4)) << (16 - 8 * k);
        }
        out[i] = argb;
    }
}

void DisplayEmulator::drawBg(const BgMap &map, const ScreenMemory &memory, int layer, const RenderTarget &t,
                             const LineTable *lines, int scrollX, int scrollY) const
{
    const uint8_t *tiles = memory.bgTiles[layer].data();
    const uint8_t bit = uint8_t(1u << layer); // fx_target::BG0 / BG1
    for (int y = 0; y < HEIGHT; y++)
    {
        // Scrolled: the 256 x 256 map wraps; its rows past the visible 24 are blank.
        const int m = t.mosaic[y];
        const int line = y - y % m; // the block's first line supplies the whole block
        const int hofs = lines ? int16_t(lines->lines[line].labelScrollX) : scrollX;
        const int vofs = lines ? int16_t(lines->lines[line].labelScrollY) : scrollY;
        const int sy = (line + vofs) & 255;
        if (sy >= BG_ROWS * 8)
            continue;
        for (int x = 0; x < WIDTH; x++)
        {
            const int sx = (x - x % m + hofs) & 255;
            const uint16_t entry = map.cells[sy / 8][sx / 8];
            const uint8_t *tile = tiles + (entry & 0x3FF) * BG_TILE_BYTES;
            const int tx = entry & (1 << 10) ? 7 - sx % 8 : sx % 8, ty = entry & (1 << 11) ? 7 - sy % 8 : sy % 8;
            const uint8_t pair = tile[ty * 4 + tx / 2]; // two pixels per byte, the left one low
            const int index = tx & 1 ? pair >> 4 : pair & 15;
            if (index == 0) // 0: transparent
                continue;
            t.write(y * WIDTH + x, toArgb(memory.bgPalette[(entry >> 12) * 16 + index]), bit);
        }
    }
}

// An image layer (an extended rotation background): screen pixel (x, y) shows map pixel
// ((refX + pa x + pb y) >> 8, (refY + pc x + pd y) >> 8); outside the 512 x 512 map,
// nothing (wrap off). 8bpp tiles from the pool, colours from an extended palette.
void DisplayEmulator::drawImage(const ImageLayerState &layer, const ScreenMemory &memory, int index,
                                 const RenderTarget &t, const LineTable *lines) const
{
    if (!layer.map)
        return;
    const ImageMap &map = *layer.map;
    const uint8_t bit = uint8_t(fx_target::BG2 << index);
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++)
        {
            // The line's placement: the table's, or the registers' (the reference point moving
            // by pb, pd per line, as the hardware moves it).
            const int m = t.mosaic[y], sx = x - x % m, sy = y - y % m;
            ImagePlacement p = layer.placement;
            if (lines)
                p = lines->lines[sy].images[index];
            else
            {
                p.refX += p.pb * sy;
                p.refY += p.pd * sy;
            }
            int mx = (p.refX + p.pa * sx) >> 8;
            int my = (p.refY + p.pc * sx) >> 8;
            constexpr int SIDE = IMAGE_MAP_CELLS * 8;
            if (layer.wrap)
            {
                mx &= SIDE - 1;
                my &= SIDE - 1;
            }
            else if (mx < 0 || my < 0 || mx >= SIDE || my >= SIDE)
                continue;
            const uint16_t entry = map.cells[my / 8][mx / 8];
            const int tile = entry & 0x3FF;
            if (tile == 0)
                continue; // blank
            const int tx = entry & (1 << 10) ? 7 - mx % 8 : mx % 8, ty = entry & (1 << 11) ? 7 - my % 8 : my % 8;
            const int pixel = memory.imageTiles[size_t(tile) * IMAGE_TILE_BYTES + size_t(ty * 8 + tx)];
            if (pixel == 0) // 0: transparent
                continue;
            t.write(y * WIDTH + x, toArgb(memory.bgExtPalette[entry >> 12][pixel]), bit);
        }
}

void DisplayEmulator::drawSprite(const OamEntry &e, const AffineMatrix *m, const ScreenMemory &memory,
                                  const RenderTarget &t, bool *covered) const
{
    if (!e.tiles.valid())
        return;
    const int w = e.width, h = e.height;
    const int boxW = m && e.doubleSize ? 2 * w : w; // the area the hardware scans
    const int boxH = m && e.doubleSize ? 2 * h : h;
    const int x0 = e.x & 0x1FF, y0 = e.y & 0xFF;    // OAM keeps 9 bits of x and 8 of y
    const uint8_t *tiles = memory.vram.data() + size_t(e.tiles.value) * SPRITE_BLOCK_BYTES;
    const int tilesPerRow = w / 8;
    const bool four = e.format == SpriteFormat::Bpp4, bitmap = e.format == SpriteFormat::Bitmap;
    // 4bpp: palette e.palette of the normal palette memory; 8bpp: extended palette e.palette.
    const uint16_t *palette = four ? memory.palette + (e.palette & 15) * 16 : memory.extPalette[e.palette & 15];

    for (int r = 0; r < boxH; r++)
    {
        const int sy = (y0 + r) & 0xFF; // past line 255 wraps to the top: the "ghost" the renderer avoids
        if (sy >= HEIGHT)
            continue;
        for (int c = 0; c < boxW; c++)
        {
            const int sx = (x0 + c) & 0x1FF; // x 256..511 wraps around to the left edge
            if (sx >= WIDTH || covered[sy * WIDTH + sx])
                continue;

            // Mosaic: the pixel at the start of the screen block supplies the whole
            // block; a block starting before the sprite's box shows nothing of it.
            // (Engine-aligned like the layers; to be compared with melonDS.)
            const int block = t.mosaic[sy];
            const int bc = c - sx % block, br = r - sy % block;
            if (bc < 0 || br < 0)
                continue;
            int tx = bc, ty = br;
            if (m)
            {
                // Backwards: which texture pixel lands here? (pc-host.html, section 2)
                const int dx = bc - boxW / 2, dy = br - boxH / 2;
                tx = ((m->pa * dx + m->pb * dy) >> 8) + w / 2;
                ty = ((m->pc * dx + m->pd * dy) >> 8) + h / 2;
                if (tx < 0 || tx >= w || ty < 0 || ty >= h)
                    continue;
            }
            if (bitmap) // rgb15 row by row; bit 15: opaque. Its own alpha, whatever the screen's.
            {
                const uint16_t p = uint16_t(tiles[(ty * w + tx) * 2] | tiles[(ty * w + tx) * 2 + 1] << 8);
                if (!(p & 0x8000))
                    continue;
                t.write(sy * WIDTH + sx, toArgb(uint16_t(p & 0x7FFF)), uint8_t(fx_target::OBJ | TRANSLUCENT),
                        uint8_t(std::clamp(int(e.alpha), 1, 15) + 1));
                covered[sy * WIDTH + sx] = true;
                continue;
            }
            const int tile = (ty / 8) * tilesPerRow + tx / 8, inTile = (ty % 8) * 8 + tx % 8;
            int index;
            if (four) // two pixels per byte, the left one in the low nibble
            {
                const uint8_t pair = tiles[tile * 32 + inTile / 2];
                index = inTile % 2 ? pair >> 4 : pair & 15;
            }
            else
                index = tiles[tile * 64 + inTile];
            if (index == 0)
                continue; // transparent
            t.write(sy * WIDTH + sx, toArgb(palette[index]),
                    uint8_t(fx_target::OBJ | (e.translucent ? TRANSLUCENT : 0)));
            covered[sy * WIDTH + sx] = true;
        }
    }
}

// A Bitmap layer: placed like an Image layer (matrix and reference point, per line), over a
// 256 x 256 layer holding the frame's picture at its top-left (a palette index per pixel, 0
// transparent; the rest transparent) and the normal background palette's colours. Read from the
// frame's state: the DS's VRAM holds the same once the changed rows are copied.
void DisplayEmulator::drawBitmap(const ImageLayerState &layer, const ScreenMemory &memory, int index,
                                 const RenderTarget &t, const LineTable *lines) const
{
    const uint8_t *pixels = layer.bitmap;
    const uint16_t *direct = layer.directBitmap; // a Camera layer's
    if (!pixels && !direct)
        return;
    const int w = layer.bitmapWidth, h = layer.bitmapHeight;
    const uint8_t bit = uint8_t(fx_target::BG2 << index);
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++)
        {
            const int m = t.mosaic[y], sx = x - x % m, sy = y - y % m;
            ImagePlacement p = layer.placement;
            if (lines)
                p = lines->lines[sy].images[index];
            else
            {
                p.refX += p.pb * sy;
                p.refY += p.pd * sy;
            }
            int mx = (p.refX + p.pa * sx) >> 8;
            int my = (p.refY + p.pc * sx) >> 8;
            if (layer.wrap)
            {
                mx &= 255;
                my &= 255;
            }
            else if (mx < 0 || my < 0 || mx >= 256 || my >= 256)
                continue;
            if (mx >= w || my >= h)
                continue;
            if (direct)
            {
                const uint16_t colour = direct[my * w + mx];
                if (colour & 0x8000)
                    t.write(y * WIDTH + x, toArgb(colour), bit);
                continue;
            }
            const uint8_t i = pixels[my * w + mx];
            if (i)
                t.write(y * WIDTH + x, toArgb(memory.bgPalette[i]), bit);
        }
}

// --- PC-only overlay text ------------------------------------------------------------------

void DisplayEmulator::drawText(uint32_t *image, int row, int col, const char *text, uint32_t color,
                                uint32_t background)
{
    for (; *text && col < TEXT_COLS; text++, col++)
    {
        if (row < 0 || row >= TEXT_ROWS || col < 0)
            continue;
        const char *glyph = font8x8_basic[uint8_t(*text) & 127];
        for (int gy = 0; gy < 8; gy++)
            for (int gx = 0; gx < 8; gx++)
                image[(row * 8 + gy) * WIDTH + col * 8 + gx] = (glyph[gy] & (1 << gx)) ? color : background;
    }
}
