// Tests for imported art (docs/learning/art.html): the converter (duality/asset_pipeline/art/art_converter.h),
// VRAM blocks, sprite palette slots, Texture::fromData, and the PC host's drawing of
// 4bpp sprites and extended palettes.

#include "duality/asset_pipeline/art/art_converter.h"
#include "duality/asset_pipeline/art/runtime_texture.h"
#include "duality/core/memory/block_allocator.h"
#include "duality/platform/pc/ds_display/display_emulator.h"
#include "duality/render/textures/sprite_palettes.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"
#include "tests/host_platform.h"
#include "third_party/lodepng/lodepng.h"

#include <filesystem>
#include <fstream>
#include <vector>

namespace {

constexpr Rgba CLEAR{0, 0, 0, 0}, RED{255, 0, 0, 255}, GREEN{0, 255, 0, 255}, BLUE{0, 0, 255, 255};

// A one-frame image of w x h pixels of `fill`.
ArtImage image(int w, int h, Rgba fill = CLEAR)
{
    ArtImage img;
    img.width = w;
    img.height = h;
    img.frames.push_back(std::vector<Rgba>(size_t(w * h), fill));
    img.durationsMs.push_back(100);
    return img;
}

void set(ArtImage &img, int x, int y, Rgba c, int frame = 0) { img.frames[size_t(frame)][size_t(y * img.width + x)] = c; }

bool bake(const ArtImage &img, BakedArt &out, std::vector<std::string> *errorsOut = nullptr,
          std::vector<std::string> *warningsOut = nullptr)
{
    std::vector<std::string> errors, warnings;
    const bool ok = bakeArt(img, "test", "test.png", out, errors, warnings);
    if (errorsOut)
        *errorsOut = errors;
    if (warningsOut)
        *warningsOut = warnings;
    return ok;
}

// Pixel (x, y) of frame `frame` of a baked texture: its palette index.
int pixel(const BakedArt &a, int x, int y, int frame = 0)
{
    const uint8_t *t = a.tiles.data() + size_t(frame) * size_t(a.bytesPerFrame());
    const int tile = (y / 8) * (a.width / 8) + x / 8, in = (y % 8) * 8 + x % 8;
    if (a.format == SpriteFormat::Bpp8)
        return t[tile * 64 + in];
    const uint8_t pair = t[tile * 32 + in / 2];
    return in % 2 ? pair >> 4 : pair & 15;
}

} // namespace

// --- Baking --------------------------------------------------------------------------------

TEST(art_colours_round_to_15_bits)
{
    CHECK(toRgb15({255, 255, 255, 255}) == 0x7FFF);
    CHECK(toRgb15({0, 0, 0, 255}) == 0);
    CHECK(toRgb15({255, 0, 0, 255}) == 31);
    CHECK(toRgb15({0, 0, 255, 255}) == 31 << 10);
    CHECK(toRgb15({4, 0, 0, 255}) == 0);  // 4 * 31 / 255 = 0.49: rounds down
    CHECK(toRgb15({5, 0, 0, 255}) == 1);  // 0.61: rounds up
}

TEST(art_few_colours_make_4bpp_with_a_sorted_palette)
{
    ArtImage img = image(8, 8);
    set(img, 0, 0, BLUE);
    set(img, 1, 0, RED);
    set(img, 2, 0, GREEN);
    set(img, 3, 0, RED);
    BakedArt a;
    CHECK(bake(img, a));
    CHECK(a.format == SpriteFormat::Bpp4);
    CHECK(a.width == 8 && a.height == 8);
    CHECK((a.palette == std::vector<uint16_t>{31, 31 << 5, 31 << 10})); // red, green, blue: sorted by value
    CHECK(pixel(a, 0, 0) == 3 && pixel(a, 1, 0) == 1 && pixel(a, 2, 0) == 2 && pixel(a, 3, 0) == 1);
    CHECK(pixel(a, 4, 0) == 0); // transparent
    CHECK(a.tiles.size() == 32); // one 4bpp tile
    CHECK(a.tiles[0] == (3 | 1 << 4)); // the left pixel in the low nibble
}

TEST(art_sixteen_colours_make_8bpp)
{
    ArtImage img = image(8, 8);
    for (int i = 0; i < 16; i++)
        set(img, i % 8, i / 8, Rgba{uint8_t(i * 16), 0, 0, 255});
    BakedArt a;
    CHECK(bake(img, a));
    CHECK(a.format == SpriteFormat::Bpp8);
    CHECK(a.palette.size() == 16);
    CHECK(a.tiles.size() == 64);
}

TEST(art_more_than_255_colours_is_an_error)
{
    ArtImage img = image(32, 16);
    for (int i = 0; i < 32 * 16; i++)
        set(img, i % 32, i / 32, Rgba{uint8_t((i % 32) * 8), uint8_t((i / 32) * 16), 0, 255}); // 512 distinct
    BakedArt a;
    std::vector<std::string> errors;
    CHECK(!bake(img, a, &errors));
    CHECK(errors.size() == 1 && errors[0].find("at most 255") != std::string::npos);
}

TEST(art_alpha_becomes_on_or_off_with_a_warning)
{
    ArtImage img = image(8, 8);
    set(img, 0, 0, Rgba{255, 0, 0, 200}); // mostly opaque: kept
    set(img, 1, 0, Rgba{0, 255, 0, 100}); // mostly transparent: dropped
    BakedArt a;
    std::vector<std::string> warnings;
    CHECK(bake(img, a, nullptr, &warnings));
    CHECK(pixel(a, 0, 0) == 1 && pixel(a, 1, 0) == 0);
    CHECK(a.palette.size() == 1);
    CHECK(a.partialAlphaPixels == 2 && warnings.size() == 1);

    BakedArt b;
    warnings.clear();
    CHECK(bake(image(8, 8, RED), b, nullptr, &warnings));
    CHECK(warnings.empty()); // fully opaque or fully transparent: no warning
}

TEST(art_is_padded_to_the_next_sprite_size_and_centred)
{
    ArtImage img = image(10, 10, RED);
    BakedArt a;
    CHECK(bake(img, a));
    CHECK(a.width == 16 && a.height == 16 && a.offsetX == 3 && a.offsetY == 3);
    CHECK(pixel(a, 2, 2) == 0 && pixel(a, 3, 3) == 1 && pixel(a, 12, 12) == 1 && pixel(a, 13, 13) == 0);

    BakedArt wide;
    CHECK(bake(image(20, 6, RED), wide)); // 32x8 is the smallest that holds 20x6
    CHECK(wide.width == 32 && wide.height == 8);

    BakedArt tall;
    CHECK(bake(image(10, 30, RED), tall)); // 16x32, not 32x32
    CHECK(tall.width == 16 && tall.height == 32);

    BakedArt big; // larger than 64x64 in one direction: a background texture (tests/render/test_background.cpp)
    CHECK(bake(image(65, 10, RED), big));
    CHECK(big.background && big.width == 65 && big.height == 10);
}

TEST(art_tiles_are_in_hardware_order)
{
    ArtImage img = image(16, 16);
    set(img, 9, 0, RED);  // tile 1 (top right), row 0, column 1
    set(img, 0, 8, BLUE); // tile 2 (bottom left)
    BakedArt a;
    CHECK(bake(img, a));
    CHECK(a.format == SpriteFormat::Bpp4);
    CHECK(a.tiles[32 + 0] == (1 << 4)); // tile 1, byte 0: pixels 0 (clear) and 1 (red, high nibble)
    CHECK(a.tiles[64 + 0] == 2);        // tile 2, byte 0: pixel 0 is blue (index 2), low nibble
}

TEST(art_frames_are_stored_one_after_another)
{
    ArtImage img = image(8, 8);
    img.frames.push_back(std::vector<Rgba>(64, CLEAR));
    img.durationsMs = {100, 16};
    set(img, 0, 0, RED, 0);
    set(img, 1, 0, GREEN, 1);
    BakedArt a;
    CHECK(bake(img, a));
    CHECK(a.frameCount == 2 && a.tiles.size() == 64);
    CHECK(pixel(a, 0, 0, 0) == 1 && pixel(a, 1, 0, 0) == 0);
    CHECK(pixel(a, 0, 0, 1) == 0 && pixel(a, 1, 0, 1) == 2);
    CHECK((a.frameTicks == std::vector<int>{6, 1})); // 100 ms = 6 frames; 16 ms = 0.96, at least 1
}

// --- Files -------------------------------------------------------------------------------------

TEST(art_names_are_paths_without_extension)
{
    CHECK(artName("art", "art/characters/robot.aseprite") == "characters/robot");
    CHECK(artName("art", "art/crosshair.png") == "crosshair");
    CHECK(artName("games/x/art", "games/x/art/a/b/c.ase") == "a/b/c");
}

TEST(art_reads_an_aseprite_still)
{
    ArtImage img;
    std::vector<std::string> errors;
    CHECK(readAseprite("tests/data/art/enemy.aseprite", img, errors));
    CHECK(errors.empty());
    CHECK(img.width == 10 && img.height == 10 && img.frames.size() == 1);
    CHECK(img.animations.empty()); // one frame: a still
    BakedArt a;
    std::vector<std::string> warnings;
    CHECK(bakeArt(img, "enemy", "enemy.aseprite", a, errors, warnings));
    CHECK(a.format == SpriteFormat::Bpp4 && a.palette.size() == 2 && a.width == 16);
}

TEST(art_layers_are_animations_when_there_are_no_tags)
{
    // robot_anim.aseprite: no tags; layers Idle (2 frames), Walk (10), Jump (19);
    // only Idle is visible. Each layer is an animation, visible or not.
    ArtImage img;
    std::vector<std::string> errors;
    CHECK(readAseprite("tests/data/art/robot_anim.aseprite", img, errors));
    CHECK(img.animations.size() == 3);
    if (img.animations.size() == 3)
    {
        CHECK(img.animations[0].name == "Idle" && img.animations[0].first == 0 && img.animations[0].count == 2);
        CHECK(img.animations[1].name == "Walk" && img.animations[1].first == 2 && img.animations[1].count == 10);
        CHECK(img.animations[2].name == "Jump" && img.animations[2].first == 12 && img.animations[2].count == 19);
    }
    CHECK(img.frames.size() == 31 && img.durationsMs.size() == 31);
    int emptyFrames = 0; // every frame of every animation shows the robot
    for (const std::vector<Rgba> &f : img.frames)
    {
        bool any = false;
        for (Rgba c : f)
            any = any || c.a != 0;
        emptyFrames += !any;
    }
    CHECK(emptyFrames == 0);
}

TEST(art_reports_unreadable_files)
{
    ArtImage img;
    std::vector<std::string> errors;
    const char junk[] = "not an aseprite file at all";
    CHECK(!readAsepriteMemory(junk, int(sizeof junk), "junk.aseprite", img, errors));
    CHECK(errors.size() == 1 && errors[0].rfind("junk.aseprite: error:", 0) == 0);
    errors.clear();
    CHECK(!readAseprite("tests/data/art/missing.aseprite", img, errors));
    CHECK(errors.size() == 1);
}

TEST(art_reads_png_and_finds_files)
{
    namespace fs = std::filesystem;
    const fs::path dir = "build/tests/art_files";
    fs::remove_all(dir);
    fs::create_directories(dir / "sub folder");
    std::vector<unsigned char> rgba(4 * 4 * 4, 0);
    rgba[0] = 255; // pixel (0, 0): opaque red
    rgba[3] = 255;
    CHECK(lodepng::encode((dir / "sub folder" / "dot.png").string(), rgba, 4, 4) == 0);
    std::ofstream(dir / "notes.txt") << "not art";

    const std::vector<std::string> files = findArtFiles(dir.string());
    CHECK(files.size() == 1);
    if (files.size() == 1)
    {
        CHECK(artName(dir.generic_string(), files[0]) == "sub folder/dot");
        BakedArt a;
        std::vector<std::string> errors, warnings;
        CHECK(convertArtFile(dir.generic_string(), files[0], a, errors, warnings));
        CHECK(a.name == "sub folder/dot" && a.width == 8 && a.height == 8 && a.palette.size() == 1);
        CHECK(pixel(a, a.offsetX, a.offsetY) == 1);
    }
    CHECK(findArtFiles("build/tests/no_such_folder").empty());
}

TEST(art_cpp_defines_one_texture_per_image)
{
    BakedArt a;
    CHECK(bake(image(8, 8, RED), a));
    a.name = "folder/red \"one\"";
    const std::string cpp = artToCpp({a});
    CHECK(cpp.find("Texture::fromData(\"folder/red \\\"one\\\"\"") != std::string::npos);
    CHECK(cpp.find("SpriteFormat::Bpp4, 8, 8, 1, 1,") != std::string::npos);
    CHECK(cpp.find("0, nullptr};") != std::string::npos); // a still: no animations
}

// --- VRAM blocks ---------------------------------------------------------------------------------

TEST(blocks_first_fit_and_free)
{
    BlockAllocator<8> b;
    CHECK(b.allocate(3) == 0);
    CHECK(b.allocate(3) == 3);
    CHECK(b.allocate(3) == -1); // 2 left
    CHECK(b.free(0));
    CHECK(!b.free(0)); // already free
    CHECK(!b.free(1)); // not the start of a run
    CHECK(b.allocate(2) == 0);
    CHECK(b.allocate(1) == 2);
    CHECK(b.used() == 6);
    CHECK(b.allocate(0) == -1 && b.allocate(9) == -1);
}

TEST(blocks_can_be_inspected_for_the_resource_monitor)
{
    BlockAllocator<8> b;
    CHECK(b.largestFree() == 8);
    CHECK(b.allocate(2) == 0);
    CHECK(b.allocate(3) == 2);
    CHECK(b.free(0)); // free: 0-1 and 5-7
    CHECK(!b.isUsed(0) && b.isUsed(2) && b.isUsed(4) && !b.isUsed(5));
    CHECK(b.runLength(2) == 3 && b.runLength(0) == 0 && b.runLength(3) == 0);
    CHECK(b.largestFree() == 3); // 5 free blocks, at most 3 in a row
}

TEST(sprite_blocks_per_format)
{
    CHECK(spriteBlocks(8, 8, SpriteFormat::Bpp4) == 1);   // 32 bytes still take a block
    CHECK(spriteBlocks(16, 16, SpriteFormat::Bpp4) == 1); // 128 bytes
    CHECK(spriteBlocks(16, 16, SpriteFormat::Bpp8) == 2);
    CHECK(spriteBlocks(64, 64, SpriteFormat::Bpp8) == 32);
}

// --- Palette slots -------------------------------------------------------------------------------

TEST(palette_slots_are_shared_and_reference_counted)
{
    const uint16_t a[] = {1, 2, 3}, sameAsA[] = {1, 2, 3}, b[] = {4, 5};
    const int sa = sprite_palettes::acquire(Engine::Main, SpriteFormat::Bpp4, a, 3);
    const int sa2 = sprite_palettes::acquire(Engine::Main, SpriteFormat::Bpp4, sameAsA, 3);
    const int sb = sprite_palettes::acquire(Engine::Main, SpriteFormat::Bpp4, b, 2);
    CHECK(sa == sa2); // equal colours share a slot
    CHECK(sb != sa);
    CHECK(sprite_palettes::used(Engine::Main, SpriteFormat::Bpp4) == 2);
    CHECK(sprite_palettes::used(Engine::Sub, SpriteFormat::Bpp4) == 0); // per screen

    const int e = sprite_palettes::acquire(Engine::Main, SpriteFormat::Bpp8, a, 3);
    CHECK(e >= 1); // extended palette 0 belongs to procedural textures

    sprite_palettes::release(Engine::Main, SpriteFormat::Bpp4, sa);
    CHECK(sprite_palettes::used(Engine::Main, SpriteFormat::Bpp4) == 2); // still one user
    sprite_palettes::release(Engine::Main, SpriteFormat::Bpp4, sa2);
    sprite_palettes::release(Engine::Main, SpriteFormat::Bpp4, sb);
    sprite_palettes::release(Engine::Main, SpriteFormat::Bpp8, e);
    CHECK(sprite_palettes::used(Engine::Main, SpriteFormat::Bpp4) == 0);
    CHECK(sprite_palettes::used(Engine::Main, SpriteFormat::Bpp8) == 0);
}

TEST(palette_slots_run_out_with_a_message)
{
    static uint16_t colours[16][1];
    int slots[16];
    for (int i = 0; i < 15; i++) // 8bpp: 15 slots (1-15)
    {
        colours[i][0] = uint16_t(i + 1);
        slots[i] = sprite_palettes::acquire(Engine::Sub, SpriteFormat::Bpp8, colours[i], 1);
    }
    colours[15][0] = 99;
    CHECK_PANICS(sprite_palettes::acquire(Engine::Sub, SpriteFormat::Bpp8, colours[15], 1));
    for (int i = 0; i < 15; i++)
        sprite_palettes::release(Engine::Sub, SpriteFormat::Bpp8, slots[i]);
}

// --- Texture::fromData ------------------------------------------------------------------------

TEST(texture_from_data_takes_tiles_and_a_palette_slot)
{
    static const uint16_t palette[] = {31, 31 << 5};
    static const uint8_t tiles[2 * 32] = {};
    static const uint16_t ticks[] = {1, 1};
    static const TextureData data{SpriteFormat::Bpp4, 8, 8, 2, 2, palette, tiles, ticks, 0, nullptr};
    Texture t = Texture::fromData("test/two_frames", data);
    CHECK(t.format() == SpriteFormat::Bpp4 && t.frameCount() == 2);
    host_platform::reset();
    t.acquire(Engine::Main);
    CHECK(host_platform::counters().uploads[0] == 1);
    CHECK(sprite_palettes::used(Engine::Main, SpriteFormat::Bpp4) == 1);
    CHECK(t.tiles(Engine::Main, 1).value == t.tiles(Engine::Main, 0).value + 1); // one block per 8x8 4bpp frame
    t.release(Engine::Main);
    CHECK(host_platform::counters().frees[0] == 1);
    CHECK(sprite_palettes::used(Engine::Main, SpriteFormat::Bpp4) == 0);
}

// --- Drawing (PC host) ------------------------------------------------------------------------

TEST(soft_4bpp_sprites_use_their_palette_of_16)
{
    DisplayEmulator e;
    const uint16_t red[] = {31}, blue[] = {31 << 10};
    e.setPalette(Engine::Main, 3 * 16 + 1, red, 1); // palette 3, colour 1: red
    e.setPalette(Engine::Main, 5 * 16 + 1, blue, 1); // palette 5, colour 1: blue
    std::vector<uint8_t> tile(32, 0);
    tile[0] = 1;      // pixel (0, 0) = 1, pixel (1, 0) = 0
    tile[1] = 1 << 4; // pixel (3, 0) = 1
    DisplayState d;
    for (int i = 0; i < 2; i++)
    {
        OamEntry &s = d[Engine::Main].sprites[i];
        s.x = int16_t(i * 16);
        s.width = s.height = 8;
        s.format = SpriteFormat::Bpp4;
        s.palette = uint8_t(i == 0 ? 3 : 5);
        s.tiles = e.upload(Engine::Main, tile.data(), 8, 8, SpriteFormat::Bpp4);
    }
    d[Engine::Main].spriteCount = 2;
    std::vector<uint32_t> top(DisplayEmulator::WIDTH * DisplayEmulator::HEIGHT), bottom(top.size());
    e.render(d, top.data(), bottom.data());
    CHECK(top[0] == DisplayEmulator::toArgb(31));
    CHECK(top[1] == DisplayEmulator::toArgb(0)); // transparent: the (black) backdrop
    CHECK(top[3] == DisplayEmulator::toArgb(31));
    CHECK(top[16] == DisplayEmulator::toArgb(31 << 10));
}

TEST(soft_8bpp_sprites_use_their_extended_palette)
{
    DisplayEmulator e;
    const uint16_t green[] = {31 << 5};
    e.setExtPalette(Engine::Main, 7, 9, green, 1); // extended palette 7, colour 9
    std::vector<uint8_t> tile(64, 9);
    DisplayState d;
    OamEntry &s = d[Engine::Main].sprites[0];
    s.width = s.height = 8;
    s.palette = 7;
    s.tiles = e.upload(Engine::Main, tile.data(), 8, 8, SpriteFormat::Bpp8);
    d[Engine::Main].spriteCount = 1;
    std::vector<uint32_t> top(DisplayEmulator::WIDTH * DisplayEmulator::HEIGHT), bottom(top.size());
    e.render(d, top.data(), bottom.data());
    CHECK(top[0] == DisplayEmulator::toArgb(31 << 5));
}

TEST(soft_frames_start_on_their_own_blocks)
{
    DisplayEmulator e;
    const uint16_t colours[] = {31, 31 << 10};
    e.setPalette(Engine::Main, 1, colours, 2);
    std::vector<uint8_t> frames(2 * 32, 0); // two 8x8 4bpp frames of 32 bytes
    frames[0] = 1;                          // frame 0, pixel (0, 0): red
    frames[32] = 2;                         // frame 1, pixel (0, 0): blue
    TileHandle t = e.upload(Engine::Main, frames.data(), 8, 8, SpriteFormat::Bpp4, 2);
    CHECK(e.vramBytesUsed(Engine::Main) == 2 * SPRITE_BLOCK_BYTES);
    DisplayState d;
    OamEntry &s = d[Engine::Main].sprites[0];
    s.width = s.height = 8;
    s.format = SpriteFormat::Bpp4;
    s.tiles = TileHandle{t.value + 1}; // frame 1
    d[Engine::Main].spriteCount = 1;
    std::vector<uint32_t> top(DisplayEmulator::WIDTH * DisplayEmulator::HEIGHT), bottom(top.size());
    e.render(d, top.data(), bottom.data());
    CHECK(top[0] == DisplayEmulator::toArgb(31 << 10));
}

// --- Textures made at run time (duality/asset_pipeline/art/runtime_texture.h) ------------------------------------

TEST(runtime_textures_come_from_an_art_folder_and_behave_like_compiled_ones)
{
    std::vector<std::string> errors, warnings;
    {
        std::vector<std::unique_ptr<RuntimeTexture>> art = loadArtFolder("tests/data/art", errors, warnings);
        CHECK(errors.empty() && art.size() == 2);
        Texture *robot = Texture::find("robot_anim");
        CHECK(robot && robot->frameCount() == 31 && robot->animationCount() == 3);
        CHECK(robot && robot->findAnimation("Walk") && robot->findAnimation("Walk")->count == 10);
        CHECK(Texture::find("enemy") != nullptr);

        // In VRAM as a compiled texture would be: uploaded with its first user, its palette in a slot.
        host_platform::reset();
        robot->acquire(Engine::Main);
        CHECK(host_platform::counters().uploads[0] == 1 && robot->tiles(Engine::Main).valid());
        robot->release(Engine::Main);
        CHECK(host_platform::counters().frees[0] == 1);

        RuntimeTexture &first = *art[0];
        CHECK(first.texture().width() == first.art().width && first.texture().data()->tiles == first.art().tiles.data());
    }
    // Gone with their owners.
    CHECK(Texture::find("robot_anim") == nullptr && Texture::find("enemy") == nullptr);
}

// Palette cycles turn a slot's colours as the clock runs: entry 1 shows entry 2's colour, and so on.
TEST(palette_cycles_turn_the_uploaded_colours)
{
    host_platform::reset();
    static const uint16_t palette[] = {rgb15(31, 0, 0), rgb15(0, 31, 0), rgb15(0, 0, 31)};
    static const uint8_t tiles[8 * 8 / 2] = {};
    static const uint16_t ticks[] = {1};
    static const uint8_t entries[] = {1, 2, 3};
    static const PaletteCycle cycles[] = {{entries, 3, 4}};
    static const TextureData data{SpriteFormat::Bpp4, 8, 8, 3, 1, palette, tiles, ticks, 0, nullptr,
                                  TextureKind::Sprite, 0, nullptr, cycles, 1};
    Texture t = Texture::fromData("test/cycling", data);
    sprite_palettes::animate(0);
    t.acquire(Engine::Main);
    const int slot = t.paletteSlot(Engine::Main);
    const uint16_t *shown = host_platform::counters().spritePalette[0] + slot * 16;
    CHECK(shown[1] == palette[0] && shown[2] == palette[1] && shown[3] == palette[2]);
    sprite_palettes::animate(3); // not a step yet
    CHECK(shown[1] == palette[0]);
    sprite_palettes::animate(4); // one step: each entry the next one's colour
    CHECK(shown[1] == palette[1] && shown[2] == palette[2] && shown[3] == palette[0]);
    sprite_palettes::animate(8);
    CHECK(shown[1] == palette[2]);
    t.release(Engine::Main);
    sprite_palettes::animate(0);
}
