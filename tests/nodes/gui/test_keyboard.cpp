// The on-screen keyboard (step 10a, docs/learning/keyboard.html): the default layout, the
// tile plan and the generated tiles (render/text/keyboard_art), and the Keyboard node:
// taps, the d-pad, pages, typing, the highlight, its Label and signals.

#include "duality/asset_pipeline/fonts/font_converter.h"
#include "duality/asset_pipeline/scenes/scene_writer.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/gui/keyboard.h"
#include "duality/nodes/servers/gui_input.h"
#include "duality/nodes/tree/scene_stage.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "duality/render/text/font.h"
#include "duality/render/text/keyboard_art.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cstring>
#include <string>
#include <vector>

using namespace keyboard_art;
using Key_ = input::Button;

namespace {

// The engine's ark10, baked from its BDF the way the build does.
BakedFont bakeArk10()
{
    BakedFont out;
    std::vector<std::string> errors;
    convertFontFile("fonts/ark10.font.json", out, errors);
    return out;
}
const BakedFont ark10Data = bakeArk10();
Font ark10("ark10", ark10Data.lineHeight, 32, 95, ark10Data.glyphs.data(), ark10Data.pixels.data());

int keyWithLabel(const Layout &l, int page, const char *text)
{
    for (int i = 0; i < l.count; i++)
    {
        char buf[2];
        if (std::strcmp(l.keys[i].label(page, buf), text) == 0)
            return i;
    }
    return -1;
}

struct Listener : Node
{
    int changes = 0, submits = 0, cancels = 0;
    void changed() { changes++; }
    void submit() { submits++; }
    void cancel() { cancels++; }
};

// A keyboard centred at (128, 400): its image covers world y 352..447, the bottom
// screen's rows 96..191.
struct Scene
{
    SceneTree tree;
    Node2D root;
    Keyboard keyboard;
    Label label;
    Listener listener;
    ScreenLayout layout;

    Scene()
    {
        input::resetActions();
        input::setMuted(false);
        input::update({});
        keyboard.position = {128, 400};
        keyboard.maxLength = 8;
        keyboard.label.setPath("../shown");
        label.setName("shown");
        root.addChild(keyboard);
        root.addChild(label);
        root.addChild(listener);
        keyboard.textChanged.connect<&Listener::changed>(&listener);
        keyboard.submitted.connect<&Listener::submit>(&listener);
        keyboard.cancelled.connect<&Listener::cancel>(&listener);
        tree.setRoot(root);
        keyboard.label.resolve(keyboard);
        tree.propagate();
    }
    ~Scene() { tree.unload(); }

    void frame(const input::RawInput &raw = {})
    {
        input::update(raw);
        tree.gui().update(tree.root(), layout);
        tree.process();
        tree.propagate();
    }
    void press(Key_ b)
    {
        input::RawInput raw;
        raw.buttons = uint32_t(b);
        frame(raw);
        frame();
    }
    // Tap the centre of key `k` (as the stylus: bottom-screen pixels).
    void tap(int k)
    {
        const Key &key = keyboard.layout().keys[k];
        const int x = (key.col * 8 + key.cols * 4), y = (key.row * 8 + key.rows * 4) + 96;
        input::RawInput raw;
        raw.touching = true;
        raw.touchX = x;
        raw.touchY = y;
        frame(raw);
        frame();
    }
};

} // namespace

TEST(default_layout_fits_the_screen_on_the_tile_grid)
{
    const Layout &l = defaultLayout();
    CHECK(l.cols * 8 <= 256 && l.rows * 8 <= 192);
    CHECK(l.count == 43);
    for (int i = 0; i < l.count; i++)
    {
        const Key &k = l.keys[i];
        CHECK(k.col + k.cols <= l.cols && k.row + k.rows <= l.rows && k.cols >= 2 && k.rows >= 2);
        for (int j = 0; j < i; j++) // no overlaps
        {
            const Key &o = l.keys[j];
            const bool apart = k.col + k.cols <= o.col || o.col + o.cols <= k.col || k.row + k.rows <= o.row ||
                               o.row + o.rows <= k.row;
            CHECK(apart);
        }
    }
    CHECK(keyAt(l, 0, 0) == -1);  // the margin
    CHECK(keyAt(l, 1, 1) == 0);   // '1'
    CHECK(keyWithLabel(l, 0, "q") == 10 && keyWithLabel(l, 1, "Q") == 10 && keyWithLabel(l, 2, "!") == 10);
}

TEST(plan_shares_border_tiles_and_repeated_labels)
{
    LabelTilePlan p;
    plan(defaultLayout(), ark10, p);
    // Every key has text cells; the digits are the same on all pages, so pages 1 and 2
    // reuse page 0's tiles for them.
    const int one = keyWithLabel(defaultLayout(), 0, "1");
    CHECK(p.textCells[0][one] != 0 && p.drawsText[0][one]);
    CHECK(p.firstTextTile[1][one] == p.firstTextTile[0][one] && !p.drawsText[1][one]);
    const int space = keyWithLabel(defaultLayout(), 0, "Space");
    CHECK(p.firstTextTile[2][space] == p.firstTextTile[0][space]);
    // A plausible total: the shared 10, a few per distinct label, far below the pool's 1023.
    CHECK(p.tileCount > 100 && p.tileCount < 400);

    // Every cell shows a tile of the run.
    for (int page = 0; page < PAGES; page++)
        for (int r = 0; r < defaultLayout().rows; r++)
            for (int c = 0; c < defaultLayout().cols; c++)
            {
                const int t = tileAt(defaultLayout(), p, page, c, r);
                CHECK(t >= 1 && t <= p.tileCount);
            }
    CHECK(tileAt(defaultLayout(), p, 0, 0, 0) == BACK_TILE);
    // A key's top-left corner cell is a shared border piece (no text reaches it).
    const Key &q = defaultLayout().keys[keyWithLabel(defaultLayout(), 0, "q")];
    CHECK(tileAt(defaultLayout(), p, 0, q.col, q.row) == FIRST_FRAME_TILE);
}

TEST(draw_writes_each_planned_tile_once)
{
    LabelTilePlan p;
    plan(defaultLayout(), ark10, p);
    std::vector<int> written(size_t(p.tileCount) + 1, 0);
    std::vector<uint8_t> pixels(size_t(p.tileCount + 1) * 64, 0);
    struct Ctx
    {
        std::vector<int> *written;
        std::vector<uint8_t> *pixels;
    } ctx{&written, &pixels};
    draw(defaultLayout(), ark10, p,
         [](void *c, int first, const uint8_t *tiles, int count) {
             Ctx &x = *static_cast<Ctx *>(c);
             for (int i = 0; i < count; i++)
             {
                 (*x.written)[size_t(first + i)]++;
                 std::memcpy(x.pixels->data() + size_t(first + i) * 64, tiles + i * 64, 64);
             }
         },
         &ctx);
    for (int t = 1; t <= p.tileCount; t++)
        CHECK(written[size_t(t)] == 1);
    // The background tile is all background; a text tile has ink.
    CHECK(pixels[64] == BACK && pixels[64 + 63] == BACK);
    const int q = keyWithLabel(defaultLayout(), 0, "q");
    const int t = p.firstTextTile[0][q];
    bool ink = false;
    for (int i = 0; i < 64; i++)
        ink |= pixels[size_t(t) * 64 + size_t(i)] == INK;
    CHECK(ink);
}

TEST(highlight_palette_brightens_only_the_keys)
{
    uint16_t normal[COLOURS], lit[COLOURS];
    palette(Color::rgb(3, 4, 7), Color::rgb(8, 8, 8), Color::rgb(31, 31, 31), false, normal);
    palette(Color::rgb(3, 4, 7), Color::rgb(8, 8, 8), Color::rgb(31, 31, 31), true, lit);
    CHECK(normal[BACK - 1] == lit[BACK - 1] && normal[INK - 1] == lit[INK - 1]);
    CHECK((lit[FACE - 1] & 31) == 8 + (31 - 8) * 3 / 8); // 3/8 of the way to white
    CHECK((normal[SHADE - 1] & 31) == 8 * 5 / 8);
}

TEST(keyboard_types_by_tap_and_by_dpad)
{
    host_platform::reset();
    Scene s;
    CHECK(s.keyboard.drawn());
    CHECK(host_platform::counters().imageWrites[int(Engine::Sub)] > 100);
    const Layout &l = s.keyboard.layout();

    s.tap(keyWithLabel(l, 0, "h"));
    s.tap(keyWithLabel(l, 0, "i"));
    CHECK(std::strcmp(s.keyboard.text(), "hi") == 0 && s.listener.changes == 2);
    CHECK(std::strcmp(s.label.text(), "hi_") == 0);
    CHECK(s.tree.gui().focus() == &s.keyboard); // a tap focuses it

    // The d-pad from 'i': right is 'o'; A types it.
    s.press(Key_::Right);
    s.press(Key_::A);
    CHECK(std::strcmp(s.keyboard.text(), "hio") == 0);
    // Down from 'o' (row 1) is 'l' (row 2).
    s.press(Key_::Down);
    s.press(Key_::A);
    CHECK(std::strcmp(s.keyboard.text(), "hiol") == 0);

    // B deletes; on empty text it cancels.
    for (int i = 0; i < 4; i++)
        s.press(Key_::B);
    CHECK(s.keyboard.text()[0] == '\0' && s.listener.cancels == 0);
    s.press(Key_::B);
    CHECK(s.listener.cancels == 1);

    // Start submits (although it is also ui_accept).
    s.press(Key_::Start);
    CHECK(s.listener.submits == 1 && s.keyboard.text()[0] == '\0');
}

TEST(shift_gives_one_capital_then_caps_lock_and_symbols)
{
    host_platform::reset();
    Scene s;
    const Layout &l = s.keyboard.layout();
    const int shift = keyWithLabel(l, 0, "Shift"), a = keyWithLabel(l, 0, "a"), sym = keyWithLabel(l, 0, "?123");
    s.tap(shift);
    CHECK(s.keyboard.page() == Page::Upper);
    s.tap(a);
    s.tap(a);
    CHECK(std::strcmp(s.keyboard.text(), "Aa") == 0 && s.keyboard.page() == Page::Lower);
    s.tap(shift);
    s.tap(shift); // caps lock
    s.tap(a);
    s.tap(a);
    CHECK(std::strcmp(s.keyboard.text(), "AaAA") == 0 && s.keyboard.page() == Page::Upper);
    s.tap(shift); // off
    CHECK(s.keyboard.page() == Page::Lower);
    s.tap(sym);
    CHECK(s.keyboard.page() == Page::Symbols);
    s.tap(keyWithLabel(l, 2, "!"));
    CHECK(std::strcmp(s.keyboard.text(), "AaAA!") == 0 && s.keyboard.page() == Page::Symbols);
    s.press(Key_::L); // L is Shift: on the symbols page the Shift key is "abc", so nothing
    s.tap(keyWithLabel(l, 2, "abc"));
    CHECK(s.keyboard.page() == Page::Lower);
    // maxLength (8) holds.
    for (int i = 0; i < 6; i++)
        s.tap(a);
    CHECK(std::strlen(s.keyboard.text()) == 8);
}

TEST(highlight_is_a_palette_swap_of_the_key_cells)
{
    host_platform::reset();
    Scene s;
    const Layout &l = s.keyboard.layout();
    s.keyboard.grabFocus();
    const int q = keyWithLabel(l, 0, "q");
    s.tap(q);
    const uint32_t v = s.keyboard.version();
    s.press(Key_::Right); // to 'w'
    CHECK(s.keyboard.version() != v);
    const Key &w = l.keys[keyWithLabel(l, 0, "w")];
    const Key &qk = l.keys[q];
    const uint16_t *cells = s.keyboard.cells();
    const int cols = s.keyboard.cellCols();
    const uint16_t litW = cells[w.row * cols + w.col], plainQ = cells[qk.row * cols + qk.col];
    CHECK((litW >> 12) != (plainQ >> 12));                // different palettes
    CHECK((litW & 0x3FF) == (plainQ & 0x3FF));            // the same border tile
    CHECK((cells[0] >> 12) == (plainQ >> 12));             // the margin: the normal palette
    // Losing the focus clears the highlight.
    s.keyboard.releaseFocus();
    CHECK((cells[w.row * cols + w.col] >> 12) == (plainQ >> 12));
}

TEST(sliding_off_a_key_types_nothing)
{
    host_platform::reset();
    Scene s;
    const Layout &l = s.keyboard.layout();
    const Key &a = l.keys[keyWithLabel(l, 0, "a")];
    input::RawInput raw;
    raw.touching = true;
    raw.touchX = a.col * 8 + 4;
    raw.touchY = 96 + a.row * 8 + 4;
    s.frame(raw);
    raw.touchX += 24; // onto 's'
    s.frame(raw);
    s.frame();
    CHECK(s.keyboard.text()[0] == '\0');
}

TEST(leaving_the_tree_frees_the_tiles_and_palettes)
{
    host_platform::reset();
    {
        Scene s;
        CHECK(s.keyboard.drawn());
    }
    CHECK(host_platform::counters().imageFrees[int(Engine::Sub)] == 1);
}

// A Keyboard draws with its scene's engine: the sub engine for a Dual scene's bottom half, a
// Single scene's own engine otherwise (so it follows its scene through swaps and moves).
TEST(keyboard_draws_with_its_scenes_engine)
{
    struct KeyboardScene
    {
        std::vector<uint8_t> bytes;
        SceneData data;
        KeyboardScene(const char *name, SceneSettings settings) : data{name, nullptr, 0}
        {
            SceneWriter w;
            w.setSettings(settings);
            w.addNode("Keyboard", "Keyboard", w.addNode("Node2D", "Root"));
            bytes = w.bytes();
            data.bytes = bytes.data();
            data.size = uint32_t(bytes.size());
        }
    };
    static const KeyboardScene dual("keyboard_dual", {});
    static const KeyboardScene top("keyboard_top", {SceneLayout::Single, Screen::Top});

    host_platform::reset();
    SceneStage stage;
    stage.loadScene(dual.data);
    const Keyboard *k = stage.tree(Engine::Main).root()->getNode<Keyboard>("Keyboard");
    CHECK(k->drawn() && k->engine() == Engine::Sub);
    CHECK(host_platform::counters().imageWrites[int(Engine::Main)] == 0);

    // A Single scene on the top screen (the main engine): its keyboard is the main engine's.
    stage.loadScene(top.data, Screen::Top);
    k = stage.tree(Engine::Main).root()->getNode<Keyboard>("Keyboard");
    CHECK(k->drawn() && k->engine() == Engine::Main);
    CHECK(host_platform::counters().imageWrites[int(Engine::Main)] > 100);
}
