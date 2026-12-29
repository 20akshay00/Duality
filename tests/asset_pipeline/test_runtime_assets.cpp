// Tests for art, fonts and maps made at run time for the editor (runtime_texture.h:
// placeholderArt; runtime_font.h; runtime_maps.h) and their pixels as plain images
// (texture_pixels.h).

#include "duality/asset_pipeline/art/runtime_texture.h"
#include "duality/asset_pipeline/art/texture_pixels.h"
#include "duality/asset_pipeline/fonts/runtime_font.h"
#include "duality/asset_pipeline/maps/runtime_maps.h"
#include "duality/asset_pipeline/models/runtime_models.h"
#include "duality/core/color.h"
#include "duality/core/hash.h"
#include "duality/core/math/geometry/collision_mesh.h"
#include "duality/render/3d/mesh.h"
#include "duality/render/3d/standard_material_3d.h"
#include "tests/check.h"

#include <algorithm>

namespace {

uint32_t at(const PixelImage &image, int x, int y) { return image.pixels[size_t(y * image.width + x)]; }

// An 8x8 4bpp sprite: pixel 0 index 1, pixel 1 index 2 (low nibble first), the rest 0.
const uint16_t PALETTE4[] = {rgb15(31, 0, 0), rgb15(0, 31, 0)};
const uint8_t TILES4[32] = {0x21};
const uint16_t TICKS[] = {1};
const TextureData DATA4{SpriteFormat::Bpp4, 8, 8, 2, 1, PALETTE4, TILES4, TICKS, 0, nullptr};
Texture texture4 = Texture::fromData("test_pixels_4bpp", DATA4);

} // namespace

TEST(texture_pixels_reads_4bpp_tiles_low_nibble_first)
{
    const PixelImage image = texturePixels(texture4, 0);
    CHECK(image.width == 8 && image.height == 8);
    CHECK(at(image, 0, 0) == argbOf(rgb15(31, 0, 0)) && at(image, 1, 0) == argbOf(rgb15(0, 31, 0)));
    CHECK(at(image, 2, 0) == 0 && at(image, 0, 1) == 0); // index 0: transparent
    CHECK(argbOf(rgb15(31, 31, 31)) == 0xFFFFFFFFu && argbOf(0) == 0xFF000000u);
}

TEST(placeholder_art_stands_in_for_a_texture_of_that_size)
{
    BakedArt art;
    CHECK(!placeholderArt("odd", 17, 5, art));
    CHECK(placeholderArt("test_stand_in", 32, 16, art));
    RuntimeTexture t(std::move(art));
    CHECK(Texture::find("test_stand_in") == &t.texture() && t.texture().width() == 32);
    const PixelImage image = texturePixels(t.texture(), 0);
    const uint32_t frame = at(image, 0, 0);
    CHECK(frame != 0 && at(image, 31, 15) == frame && at(image, 31, 0) == frame); // a frame all round
    int inside = 0;
    for (int y = 1; y < 15; y++)
        for (int x = 1; x < 31; x++)
            inside += at(image, x, y) != 0;
    CHECK(inside > 0 && inside < 30 * 14); // stripes, not a filled box
}

TEST(runtime_maps_make_the_platformers_tile_layers)
{
    std::vector<std::string> errors, warnings;
    RuntimeMaps maps;
    maps.load("examples/platformer/maps", errors, warnings);
    CHECK(errors.empty());
    const std::vector<std::string> layers = maps.layerNames();
    CHECK(std::find(layers.begin(), layers.end(), "level1/Ground") != layers.end());
    CHECK(maps.scenes().size() == 1 && maps.scenes()[0].first == "level1");
    const TileMapData *ground = TileMapData::find("level1/Ground");
    CHECK(ground && ground->tileSet().hasCollision());

    const PixelImage image = tileMapPixels(*ground);
    CHECK(image.width == ground->width() * ground->tileSet().tileSize());
    CHECK(std::count(image.pixels.begin(), image.pixels.end(), 0u) < ptrdiff_t(image.pixels.size())); // drawn
}

TEST(runtime_fonts_and_text_pixels)
{
    std::vector<std::string> errors;
    std::vector<std::unique_ptr<RuntimeFont>> fonts = loadFontFolders({"fonts", "no/such/folder"}, errors);
    CHECK(errors.empty());
    const Font *font = Font::find("ark12");
    CHECK(font);
    const PixelImage text = textPixels(*font, "Hi", rgb15(31, 31, 31), rgb15(0, 0, 0));
    CHECK(text.height == font->lineHeight() && text.width > 4);
    const auto white = std::count(text.pixels.begin(), text.pixels.end(), 0xFFFFFFFFu);
    const auto black = std::count(text.pixels.begin(), text.pixels.end(), 0xFF000000u);
    CHECK(white > 0 && black > 0); // ink and outline
}

TEST(runtime_models_make_the_cube_examples_model)
{
    std::vector<std::string> errors, warnings;
    {
        RuntimeModels models;
        models.load("examples/features_3d/models", ModelParts::All, errors, warnings);
        CHECK(errors.empty());
        CHECK(models.scenes().size() == 3); // props, walker (3D-14) and level (3D-19)
        const CollisionMesh *ground = CollisionMesh::find("level/Ground"); // made, not only named
        CHECK(ground && ground->triangleCount > 100 && ground->cellStarts);
        CHECK(std::any_of(models.scenes().begin(), models.scenes().end(), [](const auto &s) { return s.first == "props"; }));
        const Mesh *suzanne = Mesh::find("props/Suzanne"), *hut = Mesh::find("props/Hut");
        CHECK(suzanne && suzanne->surfaceCount == 1 && suzanne->surfaces[0].wordCount > 0);
        CHECK(suzanne && suzanne->surfaces[0].materialId == core::hashName("props/Clay"));
        CHECK(hut && hut->surfaceCount == 2 && hut->polygons == hut->surfaces[0].polygons + hut->surfaces[1].polygons);
        CHECK(StandardMaterial3D::find("props/Slate") && StandardMaterial3D::find("props/Planks"));
        const Texture *planks = Texture::find("props/planks");
        CHECK(planks && planks->texture3D());
        CHECK(StandardMaterial3D::find("props/Planks")->albedoTexture == planks); // found by name
    }
    CHECK(!Mesh::find("props/Suzanne") && !StandardMaterial3D::find("props/Clay")); // gone with it
}
