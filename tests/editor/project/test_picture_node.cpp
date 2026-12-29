// Tests for the node a dropped picture becomes (editor/project/node_types/picture_node.h).

#include "duality/render/textures/texture.h"
#include "editor/project/node_types/picture_node.h"
#include "tests/check.h"

TEST(a_dropped_picture_becomes_a_node_that_can_show_it)
{
    static const uint16_t PALETTE[] = {0x7FFF};
    static const uint8_t TILES[64] = {1};
    static const uint16_t TICKS[] = {1};
    static const uint16_t MAP[32 * 24] = {1};
    static const TextureData SPRITE = {SpriteFormat::Bpp8, 8, 8, 1, 1, PALETTE, TILES, TICKS, 0, nullptr};
    static const TextureData LARGE = {SpriteFormat::Bpp8,      256, 192, 1, 1, PALETTE, TILES, TICKS, 0, nullptr,
                                      TextureKind::Background, 1,   MAP};
    static const Texture sprite = Texture::fromData("drop/red_coin", SPRITE);
    static const Texture large = Texture::fromData("drop/night_sky", LARGE);

    const OrderedJson coin = pictureNode("drop/red_coin", &sprite);
    CHECK(coin["name"] == "RedCoin" && coin["type"] == "Sprite2D" && coin["props"]["texture"] == "drop/red_coin");
    // A Sprite2D stops the game with a picture larger than 64x64.
    const OrderedJson sky = pictureNode("drop/night_sky", &large);
    CHECK(sky["name"] == "NightSky" && sky["type"] == "Background2D" && sky["props"]["texture"] == "drop/night_sky");
    CHECK(pictureNode("missing", nullptr)["type"] == "Sprite2D");
}
