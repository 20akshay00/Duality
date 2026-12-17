#include "duality/asset_pipeline/art/texture_pixels.h"

#include "duality/asset_pipeline/art/texture_3d_converter.h"

#include <algorithm>

uint32_t argbOf(uint16_t c)
{
    // 5 -> 8 bits by repeating the top bits (31 -> 255), as the display emulator does.
    const uint32_t r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
    return 0xFF000000u | ((r << 3 | r >> 2) << 16) | ((g << 3 | g >> 2) << 8) | (b << 3 | b >> 2);
}

namespace {

// Palette index -> pixel for imported art: entry i (1..) is palette[i - 1]; 0 is transparent.
uint32_t dataColour(const TextureData &d, int index)
{
    return index == 0 || index > d.colourCount ? 0u : argbOf(d.palette[index - 1]);
}

// One 8x8 background tile (8bpp, 64 bytes) into `out` at (x0, y0), with flips.
void blitBgTile(const TextureData &d, uint16_t entry, PixelImage &out, int x0, int y0, bool flipX, bool flipY)
{
    const int tile = entry & 0x3FF;
    if (tile == 0)
        return; // an empty cell
    flipX = flipX != bool(entry & (1 << 10));
    flipY = flipY != bool(entry & (1 << 11));
    const uint8_t *src = d.tiles + (tile - 1) * 64;
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
        {
            const int px = x0 + (flipX ? 7 - x : x), py = y0 + (flipY ? 7 - y : y);
            if (px < 0 || py < 0 || px >= out.width || py >= out.height)
                continue;
            const uint32_t c = dataColour(d, src[y * 8 + x]);
            if (c)
                out.pixels[size_t(py) * size_t(out.width) + size_t(px)] = c;
        }
}

} // namespace

PixelImage texturePixels(const Texture &texture, int frame, const uint16_t *sharedPalette)
{
    PixelImage out;
    out.width = texture.width();
    out.height = texture.height();
    out.pixels.assign(size_t(out.width) * size_t(out.height), 0u);
    const TextureData *d = texture.data();

    if (!d) // procedural: the generator's row-by-row indices, through the shared palette
    {
        std::vector<uint8_t> indices(out.pixels.size(), 0);
        Canvas canvas{out.width, out.height, indices.data()};
        if (texture.generator())
            texture.generator()(canvas);
        for (size_t i = 0; i < indices.size(); i++)
        {
            const int k = indices[i];
            if (k)
                out.pixels[i] = sharedPalette ? argbOf(sharedPalette[k]) : 0xFF000000u | uint32_t(k * 0x010101);
        }
        return out;
    }

    if (d->kind == TextureKind::Only3D) // no 2D form: the 3D one, decoded, its art part
    {
        if (frame < 0 || frame >= d->frameCount)
            frame = 0;
        const Texture3DData &t = *d->texture3D;
        const std::vector<Rgba> texels = decodeTexture3D(t, frame);
        for (int y = 0; y < out.height && y < t.height; y++)
            for (int x = 0; x < out.width && x < t.width; x++)
            {
                const Rgba c = texels[size_t(y) * t.width + size_t(x)];
                out.pixels[size_t(y) * size_t(out.width) + size_t(x)] =
                    c.a ? uint32_t(c.a) << 24 | uint32_t(c.r) << 16 | uint32_t(c.g) << 8 | c.b : 0u;
            }
        return out;
    }

    if (d->kind == TextureKind::Background) // distinct tiles + a map of cells
    {
        const int cellsWide = (out.width + 7) / 8, cellsHigh = (out.height + 7) / 8;
        for (int cy = 0; cy < cellsHigh; cy++)
            for (int cx = 0; cx < cellsWide; cx++)
                blitBgTile(*d, d->map[cy * cellsWide + cx], out, cx * 8, cy * 8, false, false);
        return out;
    }

    // A sprite frame: 8x8 tiles left to right, top to bottom; 4bpp: two pixels a byte, low nibble first.
    // A nine-patch's frames are its pieces, each its own size from a block of its own.
    if (frame < 0 || frame >= d->frameCount || (d->ninePatch && d->ninePatch->pieces[frame].width == 0))
        frame = 0;
    const bool bpp4 = d->format == SpriteFormat::Bpp4;
    out.width = texture.frameWidth(frame);
    out.height = texture.frameHeight(frame);
    out.pixels.assign(size_t(out.width) * size_t(out.height), 0u);
    const size_t frameBytes = size_t(out.width) * size_t(out.height) / (bpp4 ? 2 : 1);
    const uint8_t *tiles = d->ninePatch ? d->tiles + size_t(d->ninePatch->pieces[frame].block) * SPRITE_BLOCK_BYTES
                                        : d->tiles + size_t(frame) * frameBytes;
    const int tilesWide = out.width / 8;
    for (int y = 0; y < out.height; y++)
        for (int x = 0; x < out.width; x++)
        {
            const int tile = (y / 8) * tilesWide + x / 8, inTile = (y % 8) * 8 + x % 8;
            int index;
            if (bpp4)
            {
                const uint8_t pair = tiles[size_t(tile) * 32 + size_t(inTile / 2)];
                index = inTile % 2 ? pair >> 4 : pair & 15;
            }
            else
                index = tiles[size_t(tile) * 64 + size_t(inTile)];
            out.pixels[size_t(y) * size_t(out.width) + size_t(x)] = dataColour(*d, index);
        }
    return out;
}

PixelImage tilePixels(const TileSet &tileSet, int tile)
{
    PixelImage out;
    out.width = out.height = tileSet.tileSize();
    out.pixels.assign(size_t(out.width) * size_t(out.height), 0u);
    const TextureData *d = tileSet.image().data();
    if (!d || tile < 0 || tile >= tileSet.tileCount())
        return out;
    const int k = tileSet.cellsPerTile();
    for (int cy = 0; cy < k; cy++)
        for (int cx = 0; cx < k; cx++)
            blitBgTile(*d, tileSet.cell(tile, cx, cy), out, cx * 8, cy * 8, false, false);
    return out;
}

PixelImage tileMapPixels(const TileMapData &map)
{
    const TileSet &set = map.tileSet();
    const int size = set.tileSize();
    PixelImage out;
    out.width = map.width() * size;
    out.height = map.height() * size;
    out.pixels.assign(size_t(out.width) * size_t(out.height), 0u);

    std::vector<PixelImage> tiles(size_t(set.tileCount())); // each tile decoded once
    std::vector<bool> decoded(tiles.size(), false);
    for (int my = 0; my < map.height(); my++)
        for (int mx = 0; mx < map.width(); mx++)
        {
            const uint16_t cell = map.cell(mx, my);
            const int tile = tile_cell::tile(cell);
            if (tile < 0 || tile >= set.tileCount())
                continue;
            if (!decoded[size_t(tile)])
            {
                tiles[size_t(tile)] = tilePixels(set, tile);
                decoded[size_t(tile)] = true;
            }
            const PixelImage &t = tiles[size_t(tile)];
            const bool fx = cell & tile_cell::FLIP_X, fy = cell & tile_cell::FLIP_Y;
            for (int y = 0; y < size; y++)
                for (int x = 0; x < size; x++)
                {
                    const uint32_t c = t.pixels[size_t((fy ? size - 1 - y : y) * size + (fx ? size - 1 - x : x))];
                    if (c)
                        out.pixels[size_t(my * size + y) * size_t(out.width) + size_t(mx * size + x)] = c;
                }
        }
    return out;
}

PixelImage textPixels(const Font &font, const char *text, uint16_t ink, uint16_t edge)
{
    PixelImage out;
    out.height = font.lineHeight();
    // The width: the pen's travel, or further if the last glyph's image reaches past it.
    int pen = 0, right = 0;
    for (const char *p = text; *p; p++)
    {
        const FontGlyph &g = font.glyph(static_cast<unsigned char>(*p));
        right = std::max(right, pen + g.x + int(g.width));
        pen += g.advance;
    }
    out.width = std::max(pen, right);
    out.pixels.assign(size_t(out.width) * size_t(out.height), 0u);
    const uint32_t inkArgb = argbOf(ink), edgeArgb = argbOf(edge);
    pen = 0;
    for (const char *p = text; *p; p++)
    {
        const FontGlyph &g = font.glyph(static_cast<unsigned char>(*p));
        for (int y = 0; y < g.height; y++)
            for (int x = 0; x < g.width; x++)
            {
                const int v = font.pixel(g, x, y), px = pen + g.x + x, py = g.y + y;
                if (v == 0 || px < 0 || py < 0 || px >= out.width || py >= out.height)
                    continue;
                out.pixels[size_t(py) * size_t(out.width) + size_t(px)] = v == Font::INK ? inkArgb : edgeArgb;
            }
        pen += g.advance;
    }
    return out;
}
