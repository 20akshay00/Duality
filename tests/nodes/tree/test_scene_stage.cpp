// SceneStage (nodes/tree/scene_stage.h): a scene per screen. Single scenes fill their
// engine's tree and leave the other alone; a Dual scene takes both; moves and swaps
// flip the engines' screens without reloading; transitions mute only their own scene;
// the trees share one block of scene memory.

#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/asset_pipeline/scenes/scene_writer.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/camera2d.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_stage.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cstring>
#include <vector>

namespace {

// A Node2D root with a Camera2D child named View (a node with `screens`).
struct StageScene
{
    std::vector<uint8_t> bytes;
    SceneData data;
    StageScene(const char *name, const char *rootName, SceneSettings settings) : data{name, nullptr, 0}
    {
        SceneWriter w;
        w.setSettings(settings);
        const int root = w.addNode("Node2D", rootName);
        w.addNode("Camera2D", "View", root);
        bytes = w.bytes();
        data.bytes = bytes.data();
        data.size = uint32_t(bytes.size());
    }
};

const StageScene dual("stage_dual", "Dual", {});
const StageScene top("stage_top", "Level", {SceneLayout::Single, Screen::Top});
const StageScene inventory("stage_inventory", "Inventory", {SceneLayout::Single, Screen::Bottom});
const StageScene map("stage_map", "Map", {SceneLayout::Single, Screen::Bottom});
scenes::Registrar registered[] = {scenes::Registrar{dual.data}, scenes::Registrar{top.data},
                                  scenes::Registrar{inventory.data}, scenes::Registrar{map.data}};

const char *rootName(const SceneTree &t) { return t.root() ? t.root()->name() : "(empty)"; }
bool named(const SceneTree &t, const char *name) { return std::strcmp(rootName(t), name) == 0; }

Screens viewScreens(SceneTree &t) { return t.root()->getNode<Camera2D>("View")->screens; }

} // namespace

TEST(stage_single_scenes_fill_their_engines_trees)
{
    SceneStage stage;
    SceneTree &main = stage.tree(Engine::Main), &sub = stage.tree(Engine::Sub);
    stage.loadScene(dual.data);
    CHECK(named(main, "Dual") && !sub.root());
    CHECK(&stage.tree(Screen::Bottom) == &main && main.drawnScreens() == Screens::Both);

    // A Single scene on the bottom: the Dual scene showed there too, so it goes.
    stage.changeScene("stage_inventory", Screen::Bottom);
    stage.applyChanges();
    CHECK(!main.root() && named(sub, "Inventory"));

    // One on the top: the bottom one runs on, untouched.
    const Node *inventoryRoot = sub.root();
    stage.changeScene("stage_top"); // its file's screen
    stage.applyChanges();
    CHECK(named(main, "Level") && sub.root() == inventoryRoot);
    CHECK(&stage.tree(Screen::Top) == &main && &stage.tree(Screen::Bottom) == &sub);
    CHECK(main.drawnScreens() == Screens::Top && sub.drawnScreens() == Screens::Bottom);

    // Their nodes are on their engines, in worlds of their own.
    CHECK(viewScreens(main) == Screens::Top && viewScreens(sub) == Screens::Bottom);
    const ScreenLayout base;
    CHECK(sub.layoutFor(base).worldTop[int(Engine::Sub)] == 0 && main.layoutFor(base).worldTop[int(Engine::Main)] == 0);

    // One block of scene memory, from its two ends.
    CHECK(main.sceneMemory().used() > 0 && sub.sceneMemory().used() > 0);
    CHECK(main.sceneMemory().available() == sub.sceneMemory().available());
    stage.unload();
}

TEST(stage_change_from_a_node_stays_on_its_screen)
{
    SceneStage stage;
    SceneTree &main = stage.tree(Engine::Main), &sub = stage.tree(Engine::Sub);
    stage.loadScene(top.data);
    stage.loadScene(inventory.data);
    const Node *level = main.root();

    sub.changeScene("stage_map"); // a node in the bottom scene asks
    stage.applyChanges();
    CHECK(named(sub, "Map") && main.root() == level);

    sub.changeScene("stage_dual"); // a Dual scene, asked for from the bottom: both screens
    stage.applyChanges();
    CHECK(named(main, "Dual") && !sub.root());
    stage.unload();
}

TEST(stage_moves_and_swaps_without_reloading)
{
    SceneStage stage;
    SceneTree &main = stage.tree(Engine::Main), &sub = stage.tree(Engine::Sub);
    stage.loadScene(top.data);
    stage.loadScene(inventory.data);
    const Node *level = main.root(), *inv = sub.root();

    stage.swapScreens();
    CHECK(!stage.mainOnBottom()); // at the end of the frame
    stage.applyChanges();
    CHECK(stage.mainOnBottom() && main.root() == level && sub.root() == inv);
    CHECK(&stage.tree(Screen::Top) == &sub && stage.screenOf(sub) == Screen::Top);
    CHECK(stage.engineOn(Screen::Bottom) == Engine::Main);

    // The inventory (now on top) moves to the bottom: the level there goes.
    stage.moveScene(Screen::Top, Screen::Bottom);
    stage.applyChanges();
    CHECK(!stage.mainOnBottom() && !main.root() && sub.root() == inv);
    CHECK(stage.screenOf(sub) == Screen::Bottom);
    CHECK_PANICS(stage.moveScene(Screen::Top, Screen::Bottom)); // nothing on the top to move

    // A Dual scene arrives the right way up.
    stage.swapScreens();
    stage.applyChanges();
    stage.changeScene("stage_dual", Screen::Top);
    stage.applyChanges();
    CHECK(!stage.mainOnBottom() && main.root() && !sub.root());
    stage.unload();
}

TEST(stage_gives_one_focus_across_both_screens)
{
    GuiInput top, bottom;
    top.pairWith(bottom);
    Button a, b;
    top.setFocus(&a);
    bottom.setFocus(&b);
    CHECK(!top.focus() && bottom.focus() == &b);
    top.setFocus(&a);
    CHECK(top.focus() == &a && !bottom.focus());
}

TEST(converter_writes_a_scenes_layout_and_screen)
{
    ConvertResult r = convertScene(R"({ "layout": "Single", "screen": "Bottom",
        "nodes": [ { "name": "Inventory", "type": "Node2D" } ] })");
    CHECK(r.ok());
    const SceneData data{"converted", r.bytes.data(), uint32_t(r.bytes.size())};
    CHECK(sceneSettings(data).layout == SceneLayout::Single && sceneSettings(data).screen == Screen::Bottom);

    r = convertScene(R"({ "nodes": [ { "name": "Level", "type": "Node2D" } ] })");
    const SceneData plain{"plain", r.bytes.data(), uint32_t(r.bytes.size())};
    CHECK(sceneSettings(plain).layout == SceneLayout::Dual);

    CHECK(!convertScene(R"({ "screen": "Bottom", "nodes": [ { "name": "A", "type": "Node2D" } ] })").ok());
    CHECK(!convertScene(R"({ "layout": "Singel", "nodes": [ { "name": "A", "type": "Node2D" } ] })").ok());
}

TEST(stage_transition_mutes_only_its_own_scene)
{
    SceneStage stage;
    SceneTree &main = stage.tree(Engine::Main), &sub = stage.tree(Engine::Sub);
    stage.loadScene(top.data);
    stage.loadScene(inventory.data);
    main.changeScene("stage_top", Transition::fade(4)); // the level restarts
    CHECK(stage.mutesInput(main) && !stage.mutesInput(sub));
    for (int i = 0; i < 4; i++)
        stage.updateTransitions();
    stage.applyChanges();
    CHECK(!stage.mutesInput(main) && main.transitioning()); // opening, with input
    stage.unload();
}

TEST(stage_swaps_under_a_transition_over_both_screens)
{
    SceneStage stage;
    SceneTree &main = stage.tree(Engine::Main), &sub = stage.tree(Engine::Sub);
    stage.loadScene(top.data);
    stage.loadScene(inventory.data);
    stage.swapScreens(Transition::fade(3));
    CHECK(stage.closing() && stage.mutesInput(main) && stage.mutesInput(sub));
    for (int i = 0; i < 2; i++)
    {
        stage.updateTransitions();
        stage.applyChanges();
        CHECK(!stage.mainOnBottom()); // not covered yet
    }
    stage.swapScreens(Transition::fade(3)); // during the "out": ignored
    stage.updateTransitions();              // covered
    stage.applyChanges();
    CHECK(stage.mainOnBottom() && stage.transitioning() && !stage.closing() && !stage.mutesInput(sub));
    stage.unload();
}

TEST(stage_changes_both_screens_in_step)
{
    SceneStage stage;
    stage.loadScene(dual.data);
    stage.changeScenes("stage_top", "stage_map", Transition::fade(2));
    CHECK_PANICS(stage.changeScenes("stage_dual", "stage_map"));
    for (int i = 0; i < 2; i++)
        stage.updateTransitions();
    stage.applyChanges();
    CHECK(named(stage.tree(Engine::Main), "Level") && named(stage.tree(Engine::Sub), "Map"));
    stage.unload();
}

// A swap with a slide across the hinge: both pictures move towards the other screen, the
// engines trade screens while both are hidden, and come in from the hinge side.
TEST(stage_slides_scenes_across_the_hinge)
{
    SceneStage stage;
    stage.loadScene(top.data);
    stage.loadScene(inventory.data);
    Renderer renderer;
    DisplayState display;
    const ScreenLayout base;
    stage.swapScreens(Transition::slide(2));
    stage.updateTransitions(); // half way out
    stage.render(renderer, base, display);
    CHECK(display[Engine::Main].effects.slideY == 96 && display[Engine::Sub].effects.slideY == -96);
    stage.applyChanges();
    stage.updateTransitions(); // covered: the swap
    stage.applyChanges();
    CHECK(stage.mainOnBottom());
    stage.updateTransitions(); // half way in: the main engine, now below, from above
    stage.render(renderer, base, display);
    CHECK(display.mainOnBottom);
    CHECK(display[Engine::Main].effects.slideY == -96 && display[Engine::Sub].effects.slideY == 96);
    stage.updateTransitions();
    stage.render(renderer, base, display);
    CHECK(!stage.transitioning() && display[Engine::Main].effects.slideY == 0 && !display[Engine::Main].effects.mask);
    stage.unload();
}
