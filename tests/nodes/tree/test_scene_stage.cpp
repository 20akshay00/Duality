// SceneStage (nodes/tree/scene_stage.h): a scene per screen. Single scenes fill their
// screen's tree and leave the other alone; a Dual scene takes both; moves and swaps
// flip the engines without reloading; the trees share one block of scene memory.

#include "duality/nodes/2d/camera2d.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/tree/scene_stage.h"
#include "duality/tools/scene_converter.h"
#include "duality/tools/scene_writer.h"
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

Screens viewScreens(SceneTree &t) { return t.root()->getNode<Camera2D>("View")->screens; }

} // namespace

TEST(stage_single_scenes_fill_their_screens_trees)
{
    SceneStage stage;
    SceneTree *trees = stage.trees();
    stage.loadScene(dual.data);
    CHECK(std::strcmp(rootName(trees[0]), "Dual") == 0 && !trees[1].root());
    CHECK(&stage.tree(Screen::Bottom) == &trees[0] && trees[0].drawnScreens() == 3);

    // A Single scene on the bottom: the Dual scene showed there too, so it goes.
    stage.changeScene("stage_inventory", Screen::Bottom);
    stage.applyChanges();
    CHECK(!trees[0].root() && std::strcmp(rootName(trees[1]), "Inventory") == 0);

    // One on the top: the bottom one runs on, untouched.
    const Node *inventoryRoot = trees[1].root();
    stage.changeScene("stage_top"); // its file's screen
    stage.applyChanges();
    CHECK(std::strcmp(rootName(trees[0]), "Level") == 0 && trees[1].root() == inventoryRoot);
    CHECK(&stage.tree(Screen::Top) == &trees[0] && &stage.tree(Screen::Bottom) == &trees[1]);
    CHECK(trees[0].drawnScreens() == 1 && trees[1].drawnScreens() == 2);

    // Their nodes are on their screens, in worlds of their own.
    CHECK(viewScreens(trees[0]) == Screens::Top && viewScreens(trees[1]) == Screens::Bottom);
    const ScreenLayout base;
    CHECK(trees[1].layoutFor(base).worldTop[1] == 0 && trees[0].layoutFor(base).worldTop[0] == 0);

    // One block of scene memory, from its two ends.
    CHECK(trees[0].sceneMemory().used() > 0 && trees[1].sceneMemory().used() > 0);
    CHECK(trees[0].sceneMemory().available() == trees[1].sceneMemory().available());
    stage.unload();
}

TEST(stage_change_from_a_node_stays_on_its_screen)
{
    SceneStage stage;
    SceneTree *trees = stage.trees();
    stage.loadScene(top.data);
    stage.loadScene(inventory.data);
    const Node *level = trees[0].root();

    trees[1].changeScene("stage_map"); // a node in the bottom scene asks
    stage.applyChanges();
    CHECK(std::strcmp(rootName(trees[1]), "Map") == 0 && trees[0].root() == level);

    trees[1].changeScene("stage_dual"); // a Dual scene, asked for from the bottom: both screens
    stage.applyChanges();
    CHECK(std::strcmp(rootName(trees[0]), "Dual") == 0 && !trees[1].root());
    stage.unload();
}

TEST(stage_moves_and_swaps_without_reloading)
{
    SceneStage stage;
    SceneTree *trees = stage.trees();
    stage.loadScene(top.data);
    stage.loadScene(inventory.data);
    const Node *level = trees[0].root(), *inv = trees[1].root();

    stage.swapScreens();
    CHECK(!stage.mainOnBottom()); // at the end of the frame
    stage.applyChanges();
    CHECK(stage.mainOnBottom() && trees[0].root() == level && trees[1].root() == inv);
    CHECK(&stage.tree(Screen::Top) == &trees[1] && stage.screenOf(trees[1]) == Screen::Top);

    // The inventory (now on top) moves to the bottom: the level there goes.
    stage.moveScene(Screen::Top, Screen::Bottom);
    stage.applyChanges();
    CHECK(!stage.mainOnBottom() && !trees[0].root() && trees[1].root() == inv);
    CHECK(stage.screenOf(trees[1]) == Screen::Bottom);
    CHECK_PANICS(stage.moveScene(Screen::Top, Screen::Bottom)); // nothing on the top to move

    // A Dual scene arrives the right way up.
    stage.swapScreens();
    stage.applyChanges();
    stage.changeScene("stage_dual", Screen::Top);
    stage.applyChanges();
    CHECK(!stage.mainOnBottom() && trees[0].root() && !trees[1].root());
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
