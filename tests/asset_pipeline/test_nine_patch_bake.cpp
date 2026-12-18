// Nine-patch art (bakeNinePatch, duality/asset_pipeline/art/art_converter.h): each piece holds its
// part of the image, edges and centre repeated from their start; the import setting is checked.

#include "duality/asset_pipeline/art/art_converter.h"
#include "duality/asset_pipeline/art/art_import_settings.h"
#include "tests/check.h"

namespace {

// 7 colours, laid out so every pixel's colour depends on where it is.
Rgba colourAt(int x, int y)
{
    const int k = (x * 3 + y * 5) % 7;
    return {uint8_t(36 * k), uint8_t(255 - 30 * k), uint8_t(20 * k), 255};
}

ArtImage panel(int width, int height)
{
    ArtImage image;
    image.width = width;
    image.height = height;
    std::vector<Rgba> pixels;
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
            pixels.push_back(colourAt(x, y));
    image.frames.push_back(pixels);
    image.durationsMs.push_back(100);
    return image;
}

// A piece's pixel as rgb15 (4bpp tiles, from the piece's block).
uint16_t pieceColour(const BakedArt &art, int piece, int px, int py)
{
    const NinePatchPiece &p = art.ninePatch->pieces[piece];
    const uint8_t *tiles = art.tiles.data() + size_t(p.block) * SPRITE_BLOCK_BYTES;
    const int tile = (py / 8) * (p.width / 8) + px / 8, inTile = (py % 8) * 8 + px % 8;
    const int byte = tiles[tile * 32 + inTile / 2];
    const int index = inTile % 2 ? byte >> 4 : byte & 15;
    return index ? art.palette[size_t(index - 1)] : 0;
}

} // namespace

TEST(nine_patch_bake_cuts_and_repeats_the_image)
{
    // Margins left 16, top 8, right 8, bottom 32; centre 13 x 9, so repeats are visible.
    const int W = 37, H = 49, L = 16, T = 8, R = 8, B = 32;
    BakedArt art;
    std::vector<std::string> errors, warnings;
    CHECK(bakeNinePatch(panel(W, H), {L, T, R, B}, "ui/box", "box.png", art, errors, warnings));
    CHECK(errors.empty() && art.ninePatch && art.format == SpriteFormat::Bpp4);
    CHECK(art.frameCount == NINE_PATCH_PIECES && art.ninePatch->blocks * SPRITE_BLOCK_BYTES == int(art.tiles.size()));
    const int cw = W - L - R, ch = H - T - B;
    bool allMatch = true;
    for (int piece = 0; piece < NINE_PATCH_PIECES; piece++)
    {
        const NinePatchPiece &p = art.ninePatch->pieces[piece];
        for (int py = 0; py < p.height; py++)
            for (int px = 0; px < p.width; px++)
            {
                int sx = 0, sy = 0;
                if (piece < 4)
                    sx = piece % 2 ? W - R + px : px, sy = piece < 2 ? py : H - B + py;
                else
                    switch (NinePatchStrip((piece - 4) / 4))
                    {
                    case NinePatchStrip::Top: sx = L + px % cw, sy = py; break;
                    case NinePatchStrip::Bottom: sx = L + px % cw, sy = H - B + py; break;
                    case NinePatchStrip::Left: sx = px, sy = T + py % ch; break;
                    case NinePatchStrip::Right: sx = W - R + px, sy = T + py % ch; break;
                    default: sx = L + px % cw, sy = T + py % ch; break;
                    }
                allMatch = allMatch && pieceColour(art, piece, px, py) == toRgb15(colourAt(sx, sy));
            }
    }
    CHECK(allMatch);
    // The top edge is 8 thick: no 64-long piece; the bottom (32 thick) has one.
    CHECK(art.ninePatch->pieces[nine_patch::pieceIndex(NinePatchStrip::Top, 0)].width == 0);
    CHECK(art.ninePatch->pieces[nine_patch::pieceIndex(NinePatchStrip::Bottom, 0)].width == 64);
}

TEST(nine_patch_bake_refuses_no_centre_and_several_frames)
{
    BakedArt art;
    std::vector<std::string> errors, warnings;
    CHECK(!bakeNinePatch(panel(32, 40), {16, 8, 16, 8}, "a", "a.png", art, errors, warnings));
    CHECK(errors.size() == 1 && errors[0].find("no centre") != std::string::npos);
    ArtImage two = panel(40, 40);
    two.frames.push_back(two.frames[0]);
    two.durationsMs.push_back(100);
    errors.clear();
    CHECK(!bakeNinePatch(two, {8, 8, 8, 8}, "a", "a.png", art, errors, warnings));
    CHECK(errors.size() == 1 && errors[0].find("one image") != std::string::npos);
}

TEST(nine_patch_import_setting_is_checked)
{
    ArtImportSettings s;
    std::vector<std::string> errors;
    CHECK(parseImportSettings(R"({ "ninePatch": [8, 16, 32, 8] })", "x", s, errors));
    CHECK(s.ninePatch && (*s.ninePatch)[2] == 32);
    for (const char *bad : {R"({ "ninePatch": [8, 16, 24, 8] })", R"({ "ninePatch": [8, 8, 8] })",
                            R"({ "ninePatch": [8, 8, 8, 8], "use": "both" })",
                            R"({ "ninePatch": [8, 8, 8, 8], "progressFrames": 4 })"})
    {
        ArtImportSettings t;
        errors.clear();
        CHECK(!parseImportSettings(bad, "x", t, errors) && errors.size() == 1);
    }
}
