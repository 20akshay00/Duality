// TextureProgressBar (nodes/gui/texture_progress_bar.h): the level shown for a value, and
// the renderer drawing it.

#include "duality/nodes/gui/texture_progress_bar.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"

namespace {

// 17 levels of a 32 x 8 bar (what { "progressFrames": 17 } makes).
const uint16_t PALETTE[1] = {0x7FFF};
const uint8_t TILES[17 * 4 * 32] = {};
const uint16_t TICKS[17] = {};
const TextureData LEVELS{SpriteFormat::Bpp4, 32, 8, 1, 17, PALETTE, TILES, TICKS, 0, nullptr};
Texture levels = Texture::fromData("bar_levels", LEVELS);

} // namespace

TEST(texture_progress_bar_shows_the_nearest_level)
{
    SceneTree tree;
    Node2D root;
    TextureProgressBar bar;
    bar.position = {40, 12};
    bar.setTexture(&levels);
    bar.setValue(75);
    root.addChild(bar);
    tree.setRoot(root);
    tree.propagate();

    CHECK(bar.size == (Vector2{32, 8}));
    CHECK(bar.shownFrame() == 12); // 75 % of 16
    bar.setValue(0);
    CHECK(bar.shownFrame() == 0);
    bar.setValue(100);
    CHECK(bar.shownFrame() == 16);
    bar.setValue(3); // 0.48 of a level: the empty one
    CHECK(bar.shownFrame() == 0);
    bar.setValue(4); // 0.64: the first
    CHECK(bar.shownFrame() == 1);

    Renderer renderer;
    DisplayState display;
    ScreenLayout layout;
    renderer.build(root, layout, display);
    CHECK(display[Engine::Main].spriteCount == 1 && display[Engine::Sub].spriteCount == 0);
    tree.unload();
}
