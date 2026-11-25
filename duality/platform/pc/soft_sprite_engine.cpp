#include "duality/platform/pc/soft_sprite_engine.h"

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

uint32_t SoftSpriteEngine::toArgb(uint16_t color)
{
    // 5-bit channels -> 8 bits: repeat the top bits in the bottom (31 -> 255, 0 -> 0).
    auto expand = [](uint32_t c) { return (c << 3) | (c >> 2); };
    uint32_t r = expand(color & 31), g = expand((color >> 5) & 31), b = expand((color >> 10) & 31);
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

// --- VRAM -----------------------------------------------------------------------------

TileHandle SoftSpriteEngine::upload(Screen screen, const uint8_t *tiles, int width, int height,
                                    SpriteFormat format, int frames)
{
    ScreenMemory &m = screens_[int(screen)];
    const int blocks = spriteBlocks(width, height, format), bytes = spriteBytes(width, height, format);
    const int first = m.blocks.allocate(blocks * frames);
    if (first < 0)
        DL_PANIC("sprite VRAM full (%s screen): can't fit %d frame%s of %dx%d (%d of %d KB in use)",
                 screen == Screen::Top ? "top" : "bottom", frames, frames == 1 ? "" : "s", width, height,
                 m.blocks.used() * SPRITE_BLOCK_BYTES / 1024, SPRITE_VRAM_BYTES / 1024);
    for (int f = 0; f < frames; f++) // each frame starts on a block of its own
        std::memcpy(m.vram.data() + size_t(first + f * blocks) * SPRITE_BLOCK_BYTES, tiles + size_t(f) * size_t(bytes),
                    size_t(bytes));
    return TileHandle{first};
}

void SoftSpriteEngine::free(Screen screen, TileHandle tiles)
{
    const bool freed = screens_[int(screen)].blocks.free(tiles.value);
    DL_ASSERT(freed, "freeTiles: not an allocated block");
}

int SoftSpriteEngine::vramBytesUsed(Screen screen) const
{
    return screens_[int(screen)].blocks.used() * SPRITE_BLOCK_BYTES;
}

void SoftSpriteEngine::setPalette(Screen screen, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 256; i++)
        screens_[int(screen)].palette[first + i] = colors[i];
}

void SoftSpriteEngine::setExtPalette(Screen screen, int palette, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 256; i++)
        screens_[int(screen)].extPalette[palette][first + i] = colors[i];
}

void SoftSpriteEngine::setBackdrop(Screen screen, uint16_t color) { screens_[int(screen)].bgPalette[0] = color; }

// --- Background layers -------------------------------------------------------------------

void SoftSpriteEngine::uploadBgTiles(Screen screen, BgLayer layer, int first, const uint8_t *tiles, int count)
{
    DL_ASSERT(first >= 0 && first + count <= BG_TILES, "uploadBgTiles: tiles %d..%d out of range", first,
              first + count - 1);
    std::memcpy(screens_[int(screen)].bgTiles[int(layer)].data() + size_t(first) * BG_TILE_BYTES, tiles,
                size_t(count) * BG_TILE_BYTES);
}

void SoftSpriteEngine::setBgPalette(Screen screen, int palette, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 16; i++)
        screens_[int(screen)].bgPalette[palette * 16 + first + i] = colors[i];
}

// --- Image layers ----------------------------------------------------------------------------

int SoftSpriteEngine::uploadImageTiles(Screen screen, const uint8_t *tiles, int count)
{
    ScreenMemory &m = screens_[int(screen)];
    const int first = m.imageBlocks.allocate(count);
    if (first < 0)
        DL_PANIC("image tiles full (%s screen): can't fit %d tiles (%d of %d in use)",
                 screen == Screen::Top ? "top" : "bottom", count, m.imageBlocks.used(), IMAGE_TILES);
    if (tiles)
        writeImageTiles(screen, first, tiles, count);
    return first;
}

void SoftSpriteEngine::writeImageTiles(Screen screen, int at, const uint8_t *tiles, int count)
{
    ScreenMemory &m = screens_[int(screen)];
    std::memcpy(m.imageTiles.data() + size_t(at) * IMAGE_TILE_BYTES, tiles, size_t(count) * IMAGE_TILE_BYTES);
}

void SoftSpriteEngine::freeImageTiles(Screen screen, int first)
{
    const bool freed = first > 0 && screens_[int(screen)].imageBlocks.free(first);
    DL_ASSERT(freed, "freeImageTiles: not an allocated run");
}

void SoftSpriteEngine::setBgExtPalette(Screen screen, int palette, int first, const uint16_t *colors, int count)
{
    for (int i = 0; i < count && first + i < 256; i++)
        screens_[int(screen)].bgExtPalette[palette & 15][first + i] = colors[i];
}

int SoftSpriteEngine::imageTilesUsed(Screen screen) const { return screens_[int(screen)].imageBlocks.used(); }

// --- Drawing -------------------------------------------------------------------------------

void SoftSpriteEngine::render(const DisplayState &state, uint32_t *top, uint32_t *bottom) const
{
    renderScreen(state[Screen::Top], screens_[0], top);
    renderScreen(state[Screen::Bottom], screens_[1], bottom);
}

void SoftSpriteEngine::renderScreen(const ScreenState &state, const ScreenMemory &memory, uint32_t *out) const
{
    // 1. Backdrop.
    const uint32_t backdrop = toArgb(memory.bgPalette[0]);
    static uint8_t source[WIDTH * HEIGHT];
    for (int i = 0; i < WIDTH * HEIGHT; i++)
    {
        out[i] = backdrop;
        source[i] = fx_target::BACKDROP;
    }
    const int mosaic = std::clamp(int(state.effects.mosaic), 1, MAX_MOSAIC);

    // 2. Back to front, by priority (3 is the back). Within a priority: layers
    //    first, the higher-numbered behind; then that priority's sprites, which
    //    are in front of layers of the same priority. (The hardware picks each
    //    pixel's sprite by OAM index first; the renderer keeps front priorities
    //    at lower indices, so drawing level by level gives the same picture.)
    for (int priority = 3; priority >= 0; priority--)
    {
        for (int layer = IMAGE_LAYERS - 1; layer >= 0; layer--) // BG3, BG2
            if (IMAGE_PRIORITY[layer] == priority)
                drawImage(state.images[layer], memory, layer, {out, source, mosaic});
        for (int layer = BG_LAYERS - 1; layer >= 0; layer--) // BG1, BG0 (the debug text: no mosaic)
            if (BG_PRIORITY[layer] == priority)
                drawBg(state.bg[layer], memory, layer, {out, source, layer == int(BgLayer::Debug) ? 1 : mosaic});
        {
            // Front to back: sprite 0 is on top, so each pixel keeps the first
            // sprite that covers it.
            bool covered[WIDTH * HEIGHT] = {};
            for (int i = 0; i < state.spriteCount; i++)
            {
                const OamEntry &e = state.sprites[i];
                if (e.priority != priority)
                    continue;
                const AffineMatrix *m =
                    e.matrix >= 0 && e.matrix < state.matrixCount ? &state.matrices[e.matrix] : nullptr;
                drawSprite(e, m, memory, {out, source, mosaic}, covered);
            }
        }
    }

    // 3. A cover (iris, wipe): inside its runs no layer shows, only the backdrop, and
    //    only there does the colour effect apply (windows 0 and 1, WININ / WINOUT).
    if (const CoverTable *cover = state.effects.cover)
        for (int y = 0; y < HEIGHT; y++)
        {
            const uint32_t line = cover->lines[y];
            for (int x = 0; x < WIDTH; x++)
                if (inCoverRun(uint16_t(line), x) || inCoverRun(uint16_t(line >> 16), x))
                {
                    out[y * WIDTH + x] = backdrop;
                    source[y * WIDTH + x] = fx_target::BACKDROP | INSIDE_COVER;
                }
        }

    // 4. Colour effect and master brightness.
    applyEffects(state.effects, source, out);
}

void SoftSpriteEngine::applyEffects(const ScreenEffects &e, const uint8_t *source, uint32_t *out)
{
    const bool colorEffect = e.effect != ColorEffect::None && e.targets != 0 && e.level > 0;
    if (!colorEffect && e.brightness == 0)
        return;
    const int level = std::min(int(e.level), MAX_EFFECT_LEVEL);
    const int bright = std::clamp(int(e.brightness), -MAX_BRIGHTNESS, MAX_BRIGHTNESS);
    for (int i = 0; i < WIDTH * HEIGHT; i++)
    {
        // Back to 5-bit channels (toArgb repeats the top bits, so >> 3 is exact).
        int c[3] = {int(out[i] >> 19) & 31, int(out[i] >> 11) & 31, int(out[i] >> 3) & 31};
        const bool effectHere = !e.cover || (source[i] & INSIDE_COVER); // with a cover: inside it only
        if (colorEffect && effectHere && (e.targets & source[i]))
            for (int &v : c) // BLDY: I + (31 - I) * EVY / 16, or I - I * EVY / 16
                v = e.effect == ColorEffect::Brighten ? v + (((31 - v) * level) >> 4) : v - ((v * level) >> 4);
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

void SoftSpriteEngine::drawBg(const BgMap &map, const ScreenMemory &memory, int layer, const Target &t) const
{
    const uint8_t *tiles = memory.bgTiles[layer].data();
    const uint8_t bit = uint8_t(1u << layer); // fx_target::BG0 / BG1
    for (int y = 0; y < HEIGHT; y++)
    {
        const int sy = y - y % t.mosaic; // the block's first line supplies the whole block
        for (int x = 0; x < WIDTH; x++)
        {
            const int sx = x - x % t.mosaic;
            const uint16_t entry = map.cells[sy / 8][sx / 8];
            const uint8_t *tile = tiles + (entry & 0x3FF) * BG_TILE_BYTES;
            const int tx = entry & (1 << 10) ? 7 - sx % 8 : sx % 8, ty = entry & (1 << 11) ? 7 - sy % 8 : sy % 8;
            const uint8_t pair = tile[ty * 4 + tx / 2]; // two pixels per byte, the left one low
            const int index = tx & 1 ? pair >> 4 : pair & 15;
            if (index == 0) // 0: transparent
                continue;
            t.out[y * WIDTH + x] = toArgb(memory.bgPalette[(entry >> 12) * 16 + index]);
            t.source[y * WIDTH + x] = bit;
        }
    }
}

// An image layer: screen pixel (x, y) shows pixel (x + scrollX, y + scrollY) of the
// window of cells; 8bpp tiles from the pool, colours from an extended palette.
void SoftSpriteEngine::drawImage(const ImageLayerState &layer, const ScreenMemory &memory, int index,
                                 const Target &t) const
{
    if (!layer.map)
        return;
    const ImageMap &map = *layer.map;
    const uint8_t bit = uint8_t(fx_target::BG2 << index);
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++)
        {
            const int mx = x - x % t.mosaic + layer.scrollX, my = y - y % t.mosaic + layer.scrollY;
            const uint16_t entry = map.cells[my / 8][mx / 8];
            const int tile = entry & 0x3FF;
            if (tile == 0)
                continue; // blank
            const int tx = entry & (1 << 10) ? 7 - mx % 8 : mx % 8, ty = entry & (1 << 11) ? 7 - my % 8 : my % 8;
            const int pixel = memory.imageTiles[size_t(tile) * IMAGE_TILE_BYTES + size_t(ty * 8 + tx)];
            if (pixel == 0) // 0: transparent
                continue;
            t.out[y * WIDTH + x] = toArgb(memory.bgExtPalette[entry >> 12][pixel]);
            t.source[y * WIDTH + x] = bit;
        }
}

void SoftSpriteEngine::drawSprite(const OamEntry &e, const AffineMatrix *m, const ScreenMemory &memory,
                                  const Target &t, bool *covered) const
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
            // (Screen-aligned like the layers; to be compared with melonDS.)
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
            t.out[sy * WIDTH + sx] = toArgb(palette[index]);
            t.source[sy * WIDTH + sx] = fx_target::OBJ;
            covered[sy * WIDTH + sx] = true;
        }
    }
}

// --- PC-only overlay text ------------------------------------------------------------------

void SoftSpriteEngine::drawText(uint32_t *image, int row, int col, const char *text, uint32_t color,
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
