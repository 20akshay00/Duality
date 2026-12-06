// ImageTexture (render/textures/image_texture.h): a 4bpp sprite image set at run time, with a palette
// slot of its own; set() rewrites its tiles and colours in place wherever it's in use.

#include "duality/render/textures/image_texture.h"
#include "duality/render/textures/sprite_palettes.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cstring>

namespace {
// A 32x32 4bpp icon (512 bytes) of one palette index, and 16 colours.
struct Icon
{
    uint8_t tiles[512];
    uint16_t palette[16];
    explicit Icon(uint8_t index, uint16_t colour)
    {
        std::memset(tiles, index | (index << 4), sizeof tiles);
        for (int i = 0; i < 16; i++)
            palette[i] = uint16_t(colour + i);
    }
};
} // namespace

TEST(image_texture_starts_transparent_as_a_4bpp_sprite)
{
    ImageTextureOf<32, 32> image("test/image_starts");
    Texture &t = image.texture();
    CHECK(t.format() == SpriteFormat::Bpp4 && t.frameCount() == 1);
    CHECK(t.width() == 32 && t.height() == 32 && t.hasOamForm());
    CHECK(Texture::find("test/image_starts") == &t);
    CHECK(t.data()->tiles[0] == 0 && t.data()->tiles[511] == 0);
}

TEST(image_textures_never_share_a_palette_slot)
{
    ImageTextureOf<32, 32> a("test/image_a"), b("test/image_b");
    const Icon icon(1, 100);
    a.set(icon.tiles, icon.palette); // not in use yet: only stored
    b.set(icon.tiles, icon.palette); // the same colours
    host_platform::reset();
    a.texture().acquire(Engine::Sub);
    b.texture().acquire(Engine::Sub);
    CHECK(a.texture().paletteSlot(Engine::Sub) != b.texture().paletteSlot(Engine::Sub));
    CHECK(sprite_palettes::used(Engine::Sub, SpriteFormat::Bpp4) == 2);
    b.texture().release(Engine::Sub);
    a.texture().release(Engine::Sub);
    CHECK(sprite_palettes::used(Engine::Sub, SpriteFormat::Bpp4) == 0);
}

TEST(image_texture_set_rewrites_tiles_and_colours_in_place)
{
    ImageTextureOf<32, 32> image("test/image_set");
    const Icon first(1, 100), second(2, 200);
    image.set(first.tiles, first.palette);
    host_platform::reset();
    image.texture().acquire(Engine::Sub);
    const int slot = image.texture().paletteSlot(Engine::Sub);
    const TileHandle tiles = image.texture().tiles(Engine::Sub);
    CHECK(host_platform::counters().spritePalette[1][slot * 16 + 1] == 101); // entry 1 on
    CHECK(host_platform::counters().uploads[1] == 1);

    image.set(second.tiles, second.palette);
    CHECK(host_platform::counters().uploads[1] == 1); // no new upload: the same blocks
    CHECK(image.texture().tiles(Engine::Sub).value == tiles.value);
    CHECK(host_platform::counters().spriteWrites == 1);
    CHECK(host_platform::counters().lastSpriteWrite.size() == 512);
    CHECK(host_platform::counters().lastSpriteWrite[0] == 0x22);
    CHECK(image.texture().paletteSlot(Engine::Sub) == slot);
    CHECK(host_platform::counters().spritePalette[1][slot * 16 + 1] == 201);
    CHECK(host_platform::counters().spritePalette[1][slot * 16 + 15] == 215);

    image.clear();
    CHECK(host_platform::counters().lastSpriteWrite[0] == 0);
    image.texture().release(Engine::Sub);
}

TEST(image_texture_set_while_unused_writes_nothing)
{
    ImageTextureOf<16, 16> image("test/image_unused");
    uint8_t tiles[128] = {};
    uint16_t palette[16] = {};
    host_platform::reset();
    image.set(tiles, palette);
    CHECK(host_platform::counters().spriteWrites == 0);
}
