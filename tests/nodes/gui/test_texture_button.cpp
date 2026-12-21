// TextureButton (nodes/gui/texture_button.h): the frame for each state, its box from the
// texture, and the renderer drawing it like a sprite.

#include "duality/core/input/input.h"
#include "duality/nodes/gui/texture_button.h"
#include "duality/nodes/servers/gui_input.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"

using Key = input::Button;

namespace {

// A 16x16 texture with four frames: normal, pressed, focused, disabled.
const uint16_t PALETTE[1] = {0x7FFF};
const uint8_t TILES[4 * 4 * 32] = {};
const uint16_t TICKS[4] = {1, 1, 1, 1};
const TextureData DATA{SpriteFormat::Bpp4, 16, 16, 1, 4, PALETTE, TILES, TICKS, 0, nullptr};
Texture states = Texture::fromData("button_states", DATA);
const TextureData ONE{SpriteFormat::Bpp4, 16, 16, 1, 1, PALETTE, TILES, TICKS, 0, nullptr};
Texture plain = Texture::fromData("button_plain", ONE);

struct Panel
{
    SceneTree tree;
    Node2D root;
    TextureButton button;
    ScreenLayout layout;
    Renderer renderer;
    DisplayState display;

    Panel()
    {
        input::resetActions();
        input::setMuted(false);
        input::update({});
        button.position = {128, 300}; // stylus (128, 44)
        button.setTexture(&states);
        root.addChild(button);
        tree.setRoot(root);
        tree.propagate();
    }
    ~Panel() { tree.unload(); }

    void frame(const input::RawInput &raw = {})
    {
        input::update(raw);
        tree.gui().update(tree.root(), layout);
        tree.propagate();
        renderer.build(root, layout, display);
    }
    static input::RawInput stylus(int x, int y)
    {
        input::RawInput raw;
        raw.touching = true;
        raw.touchX = x;
        raw.touchY = y;
        return raw;
    }
    static input::RawInput keys(Key b)
    {
        input::RawInput raw;
        raw.buttons = uint32_t(b);
        return raw;
    }
};

} // namespace

TEST(texture_button_shows_the_frame_of_its_state)
{
    Panel p;
    CHECK(p.button.size == (Vector2{16, 16})); // no size: the texture's
    p.frame();
    CHECK(p.button.shownFrame() == 0);
    CHECK(p.display[Engine::Sub].spriteCount == 1 && p.display[Engine::Main].spriteCount == 0);

    p.frame(p.stylus(130, 46)); // held inside: pressed (and focused by the tap)
    CHECK(p.button.shownFrame() == 1);
    p.frame(p.stylus(200, 100)); // slid out: not pressed
    CHECK(p.button.shownFrame() == 2);
    p.frame(); // lifted outside: focused, no press
    CHECK(p.button.shownFrame() == 2);

    p.frame(p.keys(Key::A)); // A held while focused: pressed
    CHECK(p.button.shownFrame() == 1);
    p.frame();
    p.button.disabled = true;
    CHECK(p.button.shownFrame() == 3);
}

TEST(texture_button_with_one_frame_always_shows_it)
{
    Panel p;
    p.button.setTexture(&plain);
    p.button.grabFocus();
    p.frame(p.keys(Key::A));
    CHECK(p.button.shownFrame() == 0);
    p.button.frameNormal = 7; // out of range: frame 0
    p.frame();
    CHECK(p.button.shownFrame() == 0);
}
