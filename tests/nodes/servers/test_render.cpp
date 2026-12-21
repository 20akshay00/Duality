// Tests for render/: texture tiling and reference counting, and the
// renderer's decisions (placement, matrices, screens, ordering, limits).

#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <vector>

namespace {

void noPixels(Canvas &) {}
Texture tex32 = Texture::procedural("t32", 32, 32, noPixels);
Texture tex64 = Texture::procedural("t64", 64, 64, noPixels);

// A tree with a root, rendered with the default layout (bottom screen at world y 256).
struct Scene
{
    Node2D root;
    SceneTree tree;
    Renderer renderer;
    DisplayState display;
    ScreenLayout layout;

    void start() { tree.setRoot(root); }
    void frame()
    {
        tree.propagate();
        renderer.build(root, layout, display);
    }
    const ScreenState &top() const { return display[Engine::Main]; }
    const ScreenState &bottom() const { return display[Engine::Sub]; }
};

Sprite2D *addSprite(Node &parent, Sprite2D &sprite, Texture &texture, Vector2 position,
                    Screens screens = Screens::Top)
{
    sprite.setTexture(&texture);
    sprite.setScreens(screens);
    sprite.position = position;
    parent.addChild(sprite);
    return &sprite;
}

} // namespace

// --- Textures --------------------------------------------------------------------

TEST(texture_tiles_are_8x8_blocks_in_order)
{
    // 16x8 image: two tiles side by side. Pixel (9, 1) is in tile 1, row 1, column 1.
    uint8_t rows[16 * 8] = {};
    uint8_t tiles[16 * 8] = {};
    rows[1 * 16 + 9] = 7;
    Texture::toTiles(rows, tiles, 16, 8);
    CHECK(tiles[64 + 1 * 8 + 1] == 7);
}

TEST(texture_is_uploaded_once_per_screen_and_freed_with_its_last_sprite)
{
    host_platform::reset();
    Scene scene;
    Sprite2D a, b, c;
    addSprite(scene.root, a, tex32, {50, 50});
    addSprite(scene.root, b, tex32, {80, 50});
    addSprite(scene.root, c, tex32, {80, 300}, Screens::Both);
    scene.start();

    auto &n = host_platform::counters();
    CHECK(n.uploads[0] == 1 && n.uploads[1] == 1); // shared on top; bottom only for c
    CHECK(tex32.users(Engine::Main) == 3 && tex32.users(Engine::Sub) == 1);

    scene.root.removeChild(a);
    CHECK(n.frees[0] == 0); // b and c still use it
    scene.root.removeChild(b);
    scene.root.removeChild(c);
    CHECK(n.liveTiles[0] == 0 && n.liveTiles[1] == 0);
}

TEST(changing_texture_or_screens_in_the_tree_moves_the_references)
{
    host_platform::reset();
    Scene scene;
    Sprite2D s;
    addSprite(scene.root, s, tex32, {50, 50});
    scene.start();
    s.setTexture(&tex64);
    CHECK(tex32.users(Engine::Main) == 0 && tex64.users(Engine::Main) == 1);
    s.setScreens(Screens::Bottom);
    CHECK(tex64.users(Engine::Main) == 0 && tex64.users(Engine::Sub) == 1);
    scene.root.removeChild(s);
    CHECK(host_platform::counters().liveTiles[0] == 0 && host_platform::counters().liveTiles[1] == 0);
}

TEST(destroying_a_sprite_in_the_tree_releases_its_texture)
{
    host_platform::reset();
    Scene scene;
    scene.start();
    {
        Sprite2D s;
        addSprite(scene.root, s, tex32, {50, 50});
        CHECK(tex32.users(Engine::Main) == 1);
    }
    CHECK(tex32.users(Engine::Main) == 0);
    CHECK(host_platform::counters().liveTiles[0] == 0);
}

TEST(illegal_texture_size_panics_on_upload)
{
    Texture odd = Texture::procedural("odd", 24, 24, noPixels);
    CHECK_PANICS(odd.acquire(Engine::Main));
}

// --- Renderer: placement and matrices ----------------------------------------------

TEST(unrotated_sprite_needs_no_matrix_and_is_centred)
{
    Scene scene;
    Sprite2D s;
    addSprite(scene.root, s, tex32, {100, 50});
    scene.start();
    scene.frame();

    CHECK(scene.top().spriteCount == 1 && scene.top().matrixCount == 0);
    const OamEntry &e = scene.top().sprites[0];
    CHECK(e.x == 84 && e.y == 34); // centre (100, 50) minus half of 32
    CHECK(e.matrix == -1 && !e.doubleSize);
    CHECK(scene.bottom().spriteCount == 0);
}

TEST(rotated_sprite_gets_a_matrix_and_double_size)
{
    Scene scene;
    Sprite2D s;
    addSprite(scene.root, s, tex32, {100, 50})->rotation = 8192; // 90 degrees
    scene.start();
    scene.frame();

    const OamEntry &e = scene.top().sprites[0];
    CHECK(e.matrix == 0 && e.doubleSize);
    CHECK(e.x == 68 && e.y == 18); // 64x64 box centred on (100, 50)
    // 90 degrees clockwise on screen: the inverse (screen -> texture) is
    // [0 1; -1 0] in fx8.
    const AffineMatrix &m = scene.top().matrices[0];
    CHECK(m.pa == 0 && m.pb == 256 && m.pc == -256 && m.pd == 0);
}

TEST(identical_matrices_are_shared)
{
    Scene scene;
    Sprite2D parent, kid1, kid2, other;
    addSprite(scene.root, parent, tex32, {128, 96})->rotation = 4096;
    addSprite(parent, kid1, tex32, {40, 0}); // children inherit the parent's
    addSprite(parent, kid2, tex32, {-40, 0}); // rotation exactly: same matrix
    addSprite(scene.root, other, tex32, {30, 30})->rotation = 2048;
    scene.start();
    scene.frame();

    CHECK(scene.top().spriteCount == 4);
    CHECK(scene.top().matrixCount == 2);
}

TEST(sprites_appear_only_on_allowed_screens_in_screen_coordinates)
{
    Scene scene;
    Sprite2D onBottom, inGap, straddling;
    addSprite(scene.root, onBottom, tex32, {100, 300}, Screens::Both); // bottom starts at y 256
    addSprite(scene.root, inGap, tex32, {100, 224}, Screens::Both);    // box 208..240: in the gap
    addSprite(scene.root, straddling, tex32, {50, 200}, Screens::Top); // box 184..216: top edge
    scene.start();
    scene.frame();

    CHECK(scene.bottom().spriteCount == 1);
    CHECK(scene.bottom().sprites[0].y == 300 - 256 - 16);
    CHECK(scene.top().spriteCount == 1); // only the straddling one
    CHECK(scene.top().sprites[0].y == 184);
}

TEST(higher_z_draws_first_and_later_siblings_win_ties)
{
    Scene scene;
    Sprite2D a, b, c;
    addSprite(scene.root, a, tex32, {10, 10});
    addSprite(scene.root, b, tex32, {20, 10})->zIndex = 5;
    addSprite(scene.root, c, tex32, {30, 10}); // same z as a, later in the tree
    scene.start();
    scene.frame();

    // OAM index 0 is drawn on top.
    CHECK(scene.top().sprites[0].x == 20 - 16); // b
    CHECK(scene.top().sprites[1].x == 30 - 16); // c
    CHECK(scene.top().sprites[2].x == 10 - 16); // a
}

TEST(oam_owners_are_recorded_only_when_asked)
{
    Scene scene;
    Sprite2D a, b;
    addSprite(scene.root, a, tex32, {10, 10});
    addSprite(scene.root, b, tex32, {20, 10})->zIndex = 5;
    scene.start();
    OamOwners owners;
    scene.frame(); // no record given: nothing written
    CHECK(owners.entries[0][0].node == nullptr);

    scene.renderer.recordOwners(&owners);
    scene.frame();
    CHECK(owners.entries[0][0].node == &b); // in front: entry 0
    CHECK(owners.entries[0][1].node == &a);
    CHECK(owners.entries[0][0].texture == b.texture());
    CHECK(owners.entries[0][2].node == nullptr);
    b.visible = false;
    scene.frame();
    CHECK(owners.entries[0][0].node == &a);
    CHECK(owners.entries[0][1].node == nullptr); // no stale owner
    scene.renderer.recordOwners(nullptr);
}

TEST(hidden_or_textureless_sprites_are_skipped)
{
    Scene scene;
    Node2D hiddenGroup;
    Sprite2D inHidden, noTexture;
    scene.root.addChild(hiddenGroup);
    addSprite(hiddenGroup, inHidden, tex32, {50, 50});
    scene.root.addChild(noTexture);
    hiddenGroup.visible = false;
    scene.start();
    scene.frame();
    CHECK(scene.top().spriteCount == 0);
}

TEST(zero_scale_sprite_is_skipped_without_panicking)
{
    Scene scene;
    Sprite2D s;
    addSprite(scene.root, s, tex32, {50, 50})->scale = {0, 0};
    scene.start();
    scene.frame();
    CHECK(scene.top().spriteCount == 0);
}

TEST(doubled_box_that_would_wrap_to_the_top_is_not_doubled)
{
    // A rotated 64x64 sprite at y 170 would need a 128-tall box from y 106 to
    // 234... fine. At y 200 the box (136..264) would wrap past row 255.
    Scene scene;
    Sprite2D low;
    addSprite(scene.root, low, tex64, {100, 175})->rotation = 4096; // box 111..239: fits
    Sprite2D lower;
    addSprite(scene.root, lower, tex64, {150, 200})->rotation = 4096; // box 136..264: wraps
    scene.start();
    scene.frame();

    CHECK(scene.top().spriteCount == 2);
    CHECK(scene.top().sprites[0].doubleSize == false); // `lower` (later in tree: first)
    CHECK(scene.top().sprites[0].y == 200 - 32);
    CHECK(scene.top().sprites[1].doubleSize == true);
}

// --- Renderer: hardware limits ----------------------------------------------------------

TEST(more_than_128_sprites_drops_the_extra_ones)
{
    Scene scene;
    std::vector<Sprite2D> sprites(130);
    for (int i = 0; i < 130; i++)
        addSprite(scene.root, sprites[i], tex32, {100, 50});
    scene.start();
    scene.frame();
    CHECK(scene.top().spriteCount == 128);
    CHECK(scene.renderer.stats().dropped[0] == 2);
}

TEST(more_than_32_distinct_matrices_draws_the_rest_unrotated)
{
    Scene scene;
    std::vector<Sprite2D> sprites(40);
    for (int i = 0; i < 40; i++)
        addSprite(scene.root, sprites[i], tex32, {100, 80})->rotation = 100 * (i + 1);
    scene.start();
    scene.frame();

    CHECK(scene.top().spriteCount == 40);
    CHECK(scene.top().matrixCount == 32);
    CHECK(scene.renderer.stats().unrotated[0] == 8);
    int plain = 0;
    for (int i = 0; i < 40; i++)
        if (scene.top().sprites[i].matrix == -1 && !scene.top().sprites[i].doubleSize)
            plain++;
    CHECK(plain == 8);
}

// --- Translucency (modulate's alpha: alpha blending) ------------------------------------------------------------

TEST(translucent_sprites_share_the_frontmost_ones_alpha)
{
    Scene scene;
    Sprite2D opaque, front, back, gone;
    addSprite(scene.root, opaque, tex32, {10, 10});
    addSprite(scene.root, back, tex32, {20, 10})->modulate = Color(0x7FFF, 191); // level 12
    addSprite(scene.root, front, tex32, {30, 10})->zIndex = 5;
    front.modulate = Color(0x7FFF, 128); // level 8
    addSprite(scene.root, gone, tex32, {40, 10})->modulate = Color(0x7FFF, 0); // invisible: not drawn at all
    scene.start();
    scene.frame();

    const ScreenState &top = scene.top();
    CHECK(top.spriteCount == 3);
    CHECK(top.sprites[0].x == 30 - 16 && top.sprites[0].translucent); // front
    CHECK(top.sprites[1].x == 20 - 16 && top.sprites[1].format == SpriteFormat::Bitmap); // back: its own level
    CHECK(top.sprites[1].alpha == 11);
    CHECK(top.sprites[2].x == 10 - 16 && !top.sprites[2].translucent);
    CHECK(top.effects.alpha == 8);                           // the frontmost's level
    CHECK(top.effects.alphaTargets == 0);                    // no translucent layers
    CHECK(scene.renderer.stats().alphaMismatches[0] == 0);   // back is a bitmap sprite at 12
    CHECK(scene.bottom().effects.alpha == 16);
}

TEST(a_slide_shifts_what_the_renderer_draws)
{
    Scene scene;
    Sprite2D a, b;
    addSprite(scene.root, a, tex32, {100, 50});
    addSprite(scene.root, b, tex32, {100, 180}); // pushed off the screen by the slide
    scene.layout.shiftY[0] = 40;
    scene.layout.shiftX[0] = -10;
    scene.start();
    scene.frame();
    CHECK(scene.top().spriteCount == 1);
    CHECK(scene.top().sprites[0].x == 100 - 16 - 10 && scene.top().sprites[0].y == 50 - 16 + 40);
}
