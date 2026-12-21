// Screen plans at run time (platform/screen_plan.h, render/textures/screen_plan_change.h): a scene's
// plan from its file (or the project's), applied when it loads; nodes on named layers; a
// plan changed mid-scene, with everything uploaded again.

#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/core/hash.h"
#include "duality/nodes/2d/canvas/background2d.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/textures/screen_plan_change.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"
#include "tests/host_platform.h"

namespace {

const uint16_t PALETTE[] = {rgb15(31, 31, 31)};
const uint8_t TILES[64] = {};
const uint16_t TICKS[] = {1};
const uint16_t MAP[] = {1};
const TextureData BG_DATA{SpriteFormat::Bpp8, 8, 8, 1, 1, PALETTE, TILES, TICKS, 0, nullptr,
                          TextureKind::Background, 1, MAP};
Texture bgTexture = Texture::fromData("test/plan_bg", BG_DATA);

ScreenPlan groundOnly()
{
    ScreenPlan p = ScreenPlan::standard();
    p.roles[2] = LayerRole::Off;
    p.names[2] = 0;
    p.names[3] = core::hashName("Ground");
    return p;
}

} // namespace

TEST(scene_files_carry_their_screen_plan)
{
    ConvertResult r = convertScene(R"({ "screenPlan": { "BG0": "Off", "BG2": "Off", "BG3": "Image Ground" },
        "nodes": [ { "name": "Root", "type": "Node2D" } ] })");
    CHECK(r.ok());
    SceneData data{"planned", r.bytes.data(), uint32_t(r.bytes.size())};
    const ScreenPlan plan = sceneSettings(data).plan;
    CHECK(plan.roles[0] == LayerRole::Off && plan.roles[1] == LayerRole::Labels && plan.roles[2] == LayerRole::Off);
    CHECK(plan.layerNamed(core::hashName("Ground")) == 3);

    // Without one: the project's.
    ScreenPlan project = ScreenPlan::standard();
    project.roles[0] = LayerRole::Off;
    setProjectScreenPlan(project);
    ConvertResult plain = convertScene(R"({ "nodes": [ { "name": "Root", "type": "Node2D" } ] })");
    SceneData plainData{"plain", plain.bytes.data(), uint32_t(plain.bytes.size())};
    CHECK(sceneSettings(plainData).plan == project);
    setProjectScreenPlan(ScreenPlan::standard());

    // A plan that doesn't fit is an error.
    CHECK(!convertScene(R"({ "screenPlan": { "BG2": "Bitmap A", "BG3": "Bitmap B" },
        "nodes": [ { "name": "Root", "type": "Node2D" } ] })").ok());
}

TEST(loading_a_scene_lays_its_screens_out_for_its_plan)
{
    host_platform::reset();
    ConvertResult r = convertScene(R"({ "screenPlan": { "BG2": "Off", "BG3": "Image Ground" },
        "nodes": [ { "name": "Root", "type": "Node2D" } ] })");
    SceneData data{"planned2", r.bytes.data(), uint32_t(r.bytes.size())};
    SceneTree tree;
    tree.loadScene(data);
    CHECK(screen_plan::current(Engine::Main) == groundOnly() && screen_plan::current(Engine::Sub) == groundOnly());
    CHECK(host_platform::counters().plans[0] == groundOnly());
    tree.unload();
    screen_plan::change(Engine::Main, ScreenPlan::standard());
    screen_plan::change(Engine::Sub, ScreenPlan::standard());
}

TEST(nodes_name_their_layer_and_missing_ones_are_counted)
{
    host_platform::reset();
    screen_plan::change(Engine::Main, groundOnly());
    Node2D root;
    SceneTree tree;
    tree.setRoot(root);
    Background2D ground, lost;
    ground.setTexture(&bgTexture);
    ground.layer = "Ground";
    lost.setTexture(&bgTexture);
    lost.layer = "Front"; // not in this plan
    root.addChild(ground);
    root.addChild(lost);
    Renderer renderer;
    DisplayState display;
    ScreenLayout layout;
    tree.propagate();
    renderer.build(root, layout, display);
    CHECK(display[Engine::Main][ImageLayer::Back].cells[0][0] != 0); // BG3: Ground
    CHECK(display[Engine::Main][ImageLayer::Front].cols == 0);        // BG2: off, nothing
    CHECK(renderer.stats().layerMissing[0] == 1);
    tree.unload();
    screen_plan::change(Engine::Main, ScreenPlan::standard());
}

TEST(a_plan_changed_mid_scene_uploads_the_backgrounds_again)
{
    host_platform::reset();
    Node2D root;
    SceneTree tree;
    tree.setRoot(root);
    Background2D bg;
    bg.setTexture(&bgTexture);
    root.addChild(bg);
    const int uploads = host_platform::counters().imageTiles[0];
    ScreenPlan plan = ScreenPlan::standard();
    plan.roles[0] = LayerRole::Off; // the debug text off: a new layout
    tree.setScreenPlan(&plan); // a cut: at the end of the frame
    CHECK(screen_plan::current(Engine::Main) == ScreenPlan::standard());
    CHECK(tree.applyPlanChange());
    CHECK(screen_plan::current(Engine::Main) == plan);
    CHECK(host_platform::counters().imageTiles[0] > uploads); // its tiles again, in the new pool
    tree.setScreenPlan(nullptr); // back to the scene's own (code-built: the standard plan)
    tree.applyPlanChange();
    CHECK(screen_plan::current(Engine::Main) == ScreenPlan::standard());
    tree.unload();
}
