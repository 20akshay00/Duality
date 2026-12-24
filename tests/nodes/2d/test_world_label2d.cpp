// Tests for WorldLabel2D (docs/engine-pieces-plan.md, E8b): a text drawn into a hardware sprite
// (render/2d/sprite_text). The font is test_label.cpp's "test_outline".

#include "duality/nodes/2d/canvas/camera2d.h"
#include "duality/nodes/2d/text/world_label2d.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/text/font.h"
#include "duality/render/text/label_text.h"
#include "duality/render/textures/sprite_palettes.h"
#include "tests/check.h"
#include "tests/host_platform.h"

namespace {

const Font &font() { return *Font::find("test_outline"); }

struct Scene
{
    Node2D root;
    SceneTree tree;
    Renderer renderer;
    DisplayState display;
    ScreenLayout layout;

    Scene()
    {
        host_platform::reset();
        tree.setRoot(root);
    }
    void frame()
    {
        tree.propagate();
        tree.updateCameras(layout);
        renderer.build(root, layout, display);
    }
    const ScreenState &main() const { return display[Engine::Main]; }
};

void add(Node &parent, WorldLabel2D &label, const char *text, Vector2 position)
{
    label.setFont(&font());
    label.setText(text);
    label.position = position;
    parent.addChild(label);
}

// A pixel of a 4bpp picture in tile order.
int pixel(const Texture &t, int x, int y)
{
    const uint8_t pair = t.data()->tiles[((y / 8) * (t.width() / 8) + x / 8) * 32 + (y % 8) * 4 + (x % 8) / 2];
    return x & 1 ? pair >> 4 : pair & 15;
}

int palettes() { return sprite_palettes::used(Engine::Main, SpriteFormat::Bpp4); }

} // namespace

TEST(world_label_is_one_sprite_centred_on_its_position)
{
    Scene s;
    const int before = palettes();
    WorldLabel2D label;
    add(s.root, label, "A", Vector2{100, 50});
    s.frame();
    CHECK(s.main().spriteCount == 1 && label_text::tilesUsed(Engine::Main) == 0); // nothing on the text layer
    const OamEntry &e = s.main().sprites[0];
    // "A" with its outline: 6 px wide from x = -1, a line of 8.
    CHECK(e.width == 8 && e.height == 8 && e.format == SpriteFormat::Bpp4);
    CHECK(e.y == 50 - 4);
    const Texture *t = label.updatePicture();
    CHECK(t && pixel(*t, 2, 1) == Font::INK && pixel(*t, 1, 1) == Font::EDGE && pixel(*t, 0, 0) == 0);
    CHECK(palettes() == before + 1);

    label.align = Align::Left; // the text's left end at the position: its outline 1 px left of it
    s.frame();
    CHECK(s.main().sprites[0].x == 99);

    label.removeFromParent();
    CHECK(palettes() == before && !t->tiles(Engine::Main).valid());
}

TEST(world_label_moves_without_being_drawn_again)
{
    Scene s;
    WorldLabel2D label;
    add(s.root, label, "A", Vector2{100, 50});
    s.frame();
    const uint32_t drawn = label.updatePicture()->pixelsVersion();
    const int x = s.main().sprites[0].x;
    label.position.x = 103;
    s.frame();
    CHECK(s.main().sprites[0].x == x + 3 && label.updatePicture()->pixelsVersion() == drawn);
    label.setText("g");
    s.frame();
    CHECK(label.updatePicture()->pixelsVersion() != drawn);
}

TEST(world_label_scrolls_with_the_camera)
{
    Scene s;
    WorldLabel2D label;
    add(s.root, label, "A", Vector2{128, 96});
    Camera2D camera;
    camera.position = Vector2{128, 96};
    s.root.addChild(camera);
    s.frame();
    const int x = s.main().sprites[0].x;
    camera.position.x = 138;
    s.frame();
    CHECK(s.main().sprites[0].x == x - 10);
}

TEST(world_label_takes_the_smallest_sprite_that_holds_its_text)
{
    Scene s;
    WorldLabel2D label;
    add(s.root, label, "AA", Vector2{100, 50}); // 11 px
    s.frame();
    CHECK(s.main().sprites[0].width == 16 && s.main().sprites[0].height == 8);
    label.setText("AAAA"); // 21 px: another size, in sprite memory of its own
    s.frame();
    CHECK(s.main().sprites[0].width == 32 && s.main().sprites[0].height == 8);
    label.setText("AAAA AAAA");
    label.width = 24; // two lines
    s.frame();
    CHECK(s.main().sprites[0].width == 32 && s.main().sprites[0].height == 16);
    CHECK(s.main().sprites[0].y == 50 - font().lineHeight());
    label.width = 0;
    label.setText("AAAAAAAAAAAAAAAAAAAA"); // wider than 64: clipped, and said in the log
    s.frame();
    CHECK(s.main().spriteCount == 1 && s.main().sprites[0].width == 64);
    label.setText("");
    s.frame();
    CHECK(s.main().spriteCount == 0);
}

TEST(world_labels_share_a_palette_per_colour_pair)
{
    Scene s;
    const int before = palettes();
    WorldLabel2D a, b, c;
    add(s.root, a, "A", Vector2{20, 50});
    add(s.root, b, "g", Vector2{60, 50});
    add(s.root, c, "A", Vector2{100, 50});
    c.setColor(Color::rgb(31, 0, 0));
    s.frame();
    CHECK(palettes() == before + 2);
    c.setColor(a.color());
    s.frame();
    CHECK(palettes() == before + 1 && s.main().spriteCount == 3);
}

TEST(world_label_sorts_among_sprites_and_hides)
{
    Scene s;
    WorldLabel2D back, front;
    add(s.root, front, "A", Vector2{50, 50});
    add(s.root, back, "AA", Vector2{50, 50});
    front.zIndex = 5;
    s.frame();
    CHECK(s.main().spriteCount == 2 && s.main().sprites[0].width == 8); // the lower index is in front
    front.visible = false;
    s.frame();
    CHECK(s.main().spriteCount == 1 && s.main().sprites[0].width == 16);
}

// Two labels fading at different alphas: the second is drawn from a bitmap copy of its picture. New text
// in the same size must reach the copy (it was found by the texture's address alone).
TEST(world_label_text_changed_while_fading_reaches_its_bitmap_copy)
{
    Scene s;
    WorldLabel2D first, second;
    add(s.root, first, "A", Vector2{50, 50});
    add(s.root, second, "A", Vector2{90, 50});
    first.modulate = Color(0x7FFF, 200);
    second.modulate = Color(0x7FFF, 100);
    s.frame();
    int bitmap = -1;
    for (int i = 0; i < s.main().spriteCount; i++)
        if (s.main().sprites[i].format == SpriteFormat::Bitmap)
            bitmap = i;
    CHECK(bitmap >= 0);
    const int writes = host_platform::counters().spriteWrites;
    s.frame();
    CHECK(host_platform::counters().spriteWrites == writes); // the same picture: the copy is kept
    WorldLabel2D &copied = s.main().sprites[bitmap].x > 70 ? second : first;
    copied.setText("g");
    s.frame();
    CHECK(host_platform::counters().spriteWrites == writes + 2); // the picture, and its copy
}

// Numbers changing size and place in turn, as damage numbers do: every sprite's palette holds its own
// label's colour in palette memory, whatever was taken and given back before it.
TEST(world_labels_show_their_own_colours_as_they_change)
{
    Scene s;
    const Color colours[] = {Color::rgb(31, 31, 31), Color::rgb(31, 14, 10), Color::rgb(31, 28, 14)};
    WorldLabel2D labels[9];
    for (int i = 0; i < 9; i++)
    {
        add(s.root, labels[i], "", Vector2{20 + 24 * i, 50});
        labels[i].setColor(colours[i % 3]);
    }
    const char *const texts[] = {"A", "AAA", "", "AAAAA", "gg"};
    for (int frame = 0; frame < 60; frame++)
    {
        labels[(frame * 4) % 9].setText(texts[frame % 5]);
        labels[(frame * 7) % 9].visible = frame % 3 != 0;
        s.frame();
        for (int i = 0; i < 9; i++)
        {
            const Texture *t = labels[i].visible ? labels[i].updatePicture() : nullptr;
            if (t)
                CHECK(host_platform::counters().spritePalette[0][t->paletteSlot(Engine::Main) * 16 + Font::INK] ==
                      labels[i].color().value);
        }
    }
}
