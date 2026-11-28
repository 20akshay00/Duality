#include "duality/platform/pc/display_emulator.h"

#include "duality/core/assert.h"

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
    const int first = m.blocks.allocate(blocks * frames);
    if (first < 0)
        DL_PANIC("sprite VRAM full (%s screen): can't fit %d frame%s of %dx%d (%d of %d KB in use)",
                 screen == Engine::Main ? "top" : "bottom", frames, frames == 1 ? "" : "s", width, height,
                 m.blocks.used() * SPRITE_BLOCK_BYTES / 1024, SPRITE_VRAM_BYTES / 1024);
    for (int f = 0; f < frames; f++) // each frame starts on a block of its own
        std::memcpy(m.vram.data() + size_t(first + f * blocks) * SPRITE_BLOCK_BYTES, tiles + size_t(f) * size_t(bytes),
                    size_t(bytes));
    return TileHandle{first};
}

void DisplayEmulator::free(Engine screen, TileHandle tiles)
{
    const bool freed = screens_[int(screen)].blocks.free(tiles.value);
    DL_ASSERT(freed, "freeTiles: not an allocated block");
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

int DisplayEmulator::uploadImageTiles(Engine screen, const uint8_t *tiles, int count)
{
    ScreenMemory &m = screens_[int(screen)];
    const int first = m.imageBlocks.allocate(count);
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
    std::memcpy(m.imageTiles.data() + size_t(at) * IMAGE_TILE_BYTES, tiles, size_t(count) * IMAGE_TILE_BYTES);
}

void DisplayEmulator::freeImageTiles(Engine screen, int first)
{
    const bool freed = first > 0 && screens_[int(screen)].imageBlocks.free(first);
    DL_ASSERT(freed, "freeImageTiles: not an allocated run");
}

void DisplayEmulator::setBgExtPalette(Engine screen, int palette, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 256; i++)
        screens_[int(screen)].bgExtPalette[palette & 15][first + i] = colors[i];
}

int DisplayEmulator::imageTilesUsed(Engine screen) const { return screens_[int(screen)].imageBlocks.used(); }

// --- Drawing -------------------------------------------------------------------------------

void DisplayEmulator::render(const DisplayState &state, uint32_t *top, uint32_t *bottom) const
{
    renderScreen(state[Engine::Main], screens_[0], top, true);
    renderScreen(state[Engine::Sub], screens_[1], bottom, false);
}

void DisplayEmulator::updateEcho(int echo)
{
    if ((echo > 0) == echoOn_)
        return;
    echoOn_ = echo > 0;
    BlockAllocator<SPRITE_BLOCKS> &blocks = screens_[int(Engine::Main)].blocks;
    if (!echoOn_)
    {
        blocks.setLimit(SPRITE_BLOCKS);
        return;
    }
    if (!blocks.setLimit(SPRITE_BLOCKS / 2))
        DL_PANIC("echo: the main engine's sprites use more than 64 KB of VRAM (the echo lends half of it)");
    std::fill(echoPicture_.begin(), echoPicture_.end(), uint16_t(0)); // the DS clears bank A
}

void DisplayEmulator::renderScreen(const ScreenState &state, const ScreenMemory &memory, uint32_t *out,
                                   bool main) const
{
    // 1. Backdrop.
    const uint32_t backdrop = toArgb(memory.bgPalette[0]);
    static uint8_t source[WIDTH * HEIGHT], underSource[WIDTH * HEIGHT], allowed[WIDTH * HEIGHT];
    static uint32_t under[WIDTH * HEIGHT];
    for (int i = 0; i < WIDTH * HEIGHT; i++)
    {
        out[i] = under[i] = backdrop;
        source[i] = underSource[i] = fx_target::BACKDROP;
    }
    const int mosaic = std::clamp(int(state.effects.mosaic), 1, MAX_MOSAIC);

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
        std::fill(all, all + WIDTH * HEIGHT, window_rule::ALL);
        std::fill(scratchSource, scratchSource + WIDTH * HEIGHT, uint8_t(0));
        const RenderTarget shape{scratch, scratchSource, mosaic, scratchUnder, scratchUnderSource, all};
        bool covered[WIDTH * HEIGHT] = {};
        for (int i = 0; i < state.spriteCount; i++)
        {
            const OamEntry &e = state.sprites[i];
            if (!e.window)
                continue;
            const AffineMatrix *m = e.matrix >= 0 && e.matrix < state.matrixCount ? &state.matrices[e.matrix] : nullptr;
            OamEntry drawn = e;
            drawn.window = false;
            drawSprite(drawn, m, memory, shape, covered);
        }
        for (int i = 0; i < WIDTH * HEIGHT; i++)
            objectWindow[i] = (scratchSource[i] & fx_target::OBJ) != 0;
    }
    for (int y = 0; y < HEIGHT; y++)
    {
        const LineState *line = state.lines ? &state.lines->lines[y] : nullptr;
        for (int x = 0; x < WIDTH; x++)
        {
            uint8_t rule = window_rule::ALL;
            if (w.any())
            {
                if (w.enabled[0] && line && inMaskSpan(line->window0, x))
                    rule = w.inside[0];
                else if (w.enabled[1] && line && inMaskSpan(line->window1, x))
                    rule = w.inside[1];
                else if (w.enabled[2] && objectWindow[y * WIDTH + x])
                    rule = w.inside[2];
                else
                    rule = w.outside;
            }
            allowed[y * WIDTH + x] = rule;
        }
    }
    const RenderTarget target{out, source, mosaic, under, underSource, allowed};

    // 2. Back to front, by priority (3 is the back). Within a priority: layers
    //    first, the higher-numbered behind; then that priority's sprites, which
    //    are in front of layers of the same priority. (The hardware picks each
    //    pixel's sprite by OAM index first; the renderer keeps front priorities
    //    at lower indices, so drawing level by level gives the same picture.)
    for (int priority = 3; priority >= 0; priority--)
    {
        for (int layer = IMAGE_LAYERS - 1; layer >= 0; layer--) // BG3, BG2
            if (IMAGE_PRIORITY[layer] == priority)
                drawImage(state.images[layer], memory, layer, target, state.lines);
        for (int layer = BG_LAYERS - 1; layer >= 0; layer--) // BG1, BG0 (the debug text: no mosaic)
            if (BG_PRIORITY[layer] == priority)
            {
                // The text layer follows a slide (its scroll registers, or the line table's); the
                // debug text stays.
                RenderTarget t = target;
                if (layer == int(BgLayer::Debug))
                    t.mosaic = 1;
                if (layer == int(BgLayer::Labels))
                    drawBg(state.bg[layer], memory, layer, t, state.lines, -state.effects.slideX, -state.effects.slideY);
                else
                    drawBg(state.bg[layer], memory, layer, t);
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
                drawSprite(e, m, memory, target, covered);
            }
        }
    }

    // 3. Colour effect and master brightness (the effect where the windows allow it).
    applyEffects(state.effects, source, out, under, underSource, allowed,
                 main && state.effects.echo > 0 ? echoPicture_.data() : nullptr);
}

void DisplayEmulator::applyEffects(const ScreenEffects &e, const uint8_t *source, uint32_t *out, const uint32_t *under,
                                   const uint8_t *underSource, const uint8_t *allowed, uint16_t *echo)
{
    const bool colorEffect = e.effect != ColorEffect::None && e.targets != 0 && e.level > 0;
    const bool alphaLayers = e.effect == ColorEffect::None && e.alphaTargets != 0; // one mode per engine
    const int eva = std::min(int(e.alpha), 16), evb = 16 - eva;
    constexpr uint8_t SECOND = fx_target::BG1 | fx_target::BG2 | fx_target::BG3 | fx_target::OBJ | fx_target::BACKDROP;
    const bool translucentSprites = // they blend whatever the rest
        std::any_of(source, source + WIDTH * HEIGHT, [](uint8_t s) { return (s & TRANSLUCENT) != 0; });
    if (!colorEffect && !alphaLayers && !translucentSprites && e.brightness == 0 && !echo)
        return;
    const int echoNew = 16 - std::min(int(e.echo), 15), echoOld = 16 - echoNew;
    const int level = std::min(int(e.level), MAX_EFFECT_LEVEL);
    const int bright = std::clamp(int(e.brightness), -MAX_BRIGHTNESS, MAX_BRIGHTNESS);
    for (int i = 0; i < WIDTH * HEIGHT; i++)
    {
        // Back to 5-bit channels (toArgb repeats the top bits, so >> 3 is exact).
        int c[3] = {int(out[i] >> 19) & 31, int(out[i] >> 11) & 31, int(out[i] >> 3) & 31};
        const bool effectHere = (allowed[i] & window_rule::EFFECTS) != 0;
        const uint8_t layer = source[i] & 0x3F, below = underSource[i] & 0x3F;
        // Alpha: a translucent sprite (any mode), or a translucent layer (alpha mode), over a
        // second target: min(31, (A * EVA + B * EVB) / 16). It replaces the brighten / darken.
        const bool blend = effectHere && (below & SECOND) &&
                           ((source[i] & TRANSLUCENT) || (alphaLayers && (layer & e.alphaTargets)));
        if (blend)
        {
            const int b[3] = {int(under[i] >> 19) & 31, int(under[i] >> 11) & 31, int(under[i] >> 3) & 31};
            for (int k = 0; k < 3; k++)
                c[k] = std::min(31, (c[k] * eva + b[k] * evb) >> 4);
        }
        else if (colorEffect && effectHere && (e.targets & layer))
            for (int &v : c) // BLDY: I + (31 - I) * EVY / 16, or I - I * EVY / 16
                v = e.effect == ColorEffect::Brighten ? v + (((31 - v) * level) >> 4) : v - ((v * level) >> 4);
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
        const int line = y - y % t.mosaic; // the block's first line supplies the whole block
        const int hofs = lines ? int16_t(lines->lines[line].labelScrollX) : scrollX;
        const int vofs = lines ? int16_t(lines->lines[line].labelScrollY) : scrollY;
        const int sy = (line + vofs) & 255;
        if (sy >= BG_ROWS * 8)
            continue;
        for (int x = 0; x < WIDTH; x++)
        {
            const int sx = (x - x % t.mosaic + hofs) & 255;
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
            const int sx = x - x % t.mosaic, sy = y - y % t.mosaic;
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
    const bool four = e.format == SpriteFormat::Bpp4;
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
            const int bc = c - sx % t.mosaic, br = r - sy % t.mosaic;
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
