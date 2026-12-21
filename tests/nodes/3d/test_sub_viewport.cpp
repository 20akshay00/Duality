// Render-to-texture (3D-16, docs/learning/3d.html section 6b): SubViewport's cameras aren't the scene's; with the
// 3DViewport recipe SceneStage gives a viewport the frame after each scene frame (Always) or one frame
// (Once); a material naming a viewport shows its place in the ViewportCapture bank.

#include "duality/asset_pipeline/scenes/scene_writer.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/sub_viewport.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/servers/renderer_3d.h"
#include "duality/nodes/tree/scene_stage.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/pc/ds_display/geometry_engine.h"
#include "duality/render/textures/screen_plan_change.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <vector>

namespace {

ScreenPlan viewportPlan() // the main engine's: 3D on BG0, BG2 left for the scene's capture
{
    ScreenPlan p;
    p.roles[0] = LayerRole::ThreeD;
    p.roles[2] = p.roles[3] = LayerRole::Off;
    return p;
}

struct ViewportScene
{
    std::vector<uint8_t> bytes;
    SceneData data;
    ViewportScene(const char *name, ViewportUpdateMode mode) : data{name, nullptr, 0}
    {
        SceneWriter w;
        w.setSettings({SceneLayout::Single, Screen::Top, viewportPlan(), VramRecipe::viewport3D()});
        const int root = w.addNode("Node3D", "Root");
        w.addNode("Camera3D", "Camera", root);
        const int tv = w.addNode("SubViewport", "Tv", root);
        w.setEnum(tv, "updateMode", int32_t(mode));
        w.addNode("Camera3D", "TvCamera", tv);
        bytes = w.bytes();
        data.bytes = bytes.data();
        data.size = uint32_t(bytes.size());
    }
};

const ViewportScene always("viewport_always", ViewportUpdateMode::Always);
const ViewportScene once("viewport_once", ViewportUpdateMode::Once);

// The viewport each of `frames` frames draws (-1: the scene).
std::vector<int> drawnViewports(SceneStage &stage, int frames)
{
    Renderer renderer;
    DisplayState display;
    const ScreenLayout base;
    std::vector<int> out;
    for (int i = 0; i < frames; i++)
    {
        stage.process();
        stage.render(renderer, base, display);
        out.push_back(display.threeD.viewport);
    }
    return out;
}

void restore2D() { screen_plan::change(VramRecipe::twoD(), ScreenPlan::standard(), ScreenPlan::standard()); }

} // namespace

TEST(a_camera_under_a_sub_viewport_is_not_the_scenes)
{
    Node root;
    SubViewport viewport;
    Camera3D tvCamera, camera;
    root.addChild(viewport);
    viewport.addChild(tvCamera);
    root.addChild(camera);
    SceneTree tree;
    tree.setRoot(root);
    CHECK(Camera3D::currentIn(root) == &camera); // first in tree order, but the viewport's own
    CHECK(viewport.camera() == &tvCamera);
    tvCamera.setCurrent(true); // doesn't take the scene's view, nor clear the scene's camera
    camera.setCurrent(true);
    CHECK(tvCamera.isCurrent() && Camera3D::currentIn(root) == &camera);
}

TEST(a_viewport_texture_is_its_place_in_the_capture_bank)
{
    const renderer_3d::AlbedoTexture t = renderer_3d::viewportTexture(1, 2);
    CHECK(t.ready && t.width == 128 && t.height == 128);
    CHECK((t.imageParameter & 0xFFFF) == (128 * 1024 + 2 * 32 * 1024) / 8); // slot 1, third picture
    CHECK(((t.imageParameter >> 20) & 7) == 4 && ((t.imageParameter >> 23) & 7) == 4); // 128 x 128
    CHECK(((t.imageParameter >> 26) & 7) == 7); // Direct colour, as captured
}

TEST(an_always_viewport_takes_every_other_frame)
{
    host_platform::reset();
    restore2D();
    {
        SceneStage stage;
        stage.loadScene(always.data);
        CHECK(screen_plan::vram().capture.viewports());
        CHECK((drawnViewports(stage, 4) == std::vector<int>{0, -1, 0, -1}));
        stage.unload();
    }
    restore2D();
}

TEST(a_once_viewport_takes_one_frame_then_is_disabled)
{
    host_platform::reset();
    restore2D();
    {
        SceneStage stage;
        stage.loadScene(once.data);
        CHECK((drawnViewports(stage, 4) == std::vector<int>{0, -1, -1, -1}));
        Node *tv = stage.tree(Engine::Main).root()->findChild("Tv");
        CHECK(tv && tv->as<SubViewport>()->updateMode == ViewportUpdateMode::Disabled);
        tv->as<SubViewport>()->updateMode = ViewportUpdateMode::Once; // the game asks again
        CHECK((drawnViewports(stage, 3) == std::vector<int>{0, -1, -1}));
        stage.unload();
    }
    restore2D();
}

TEST(without_the_viewport_recipe_viewports_draw_nothing)
{
    host_platform::reset();
    restore2D();
    {
        SceneStage stage;
        stage.loadScene(always.data);
        const VramRecipe plain = VramRecipe::threeD();
        stage.setVramRecipe(&plain);
        stage.applyChanges();
        CHECK((drawnViewports(stage, 3) == std::vector<int>{-1, -1, -1}));
        stage.unload();
    }
    restore2D();
}

TEST(a_viewports_picture_has_a_solid_background_in_its_list)
{
    Node root; // nothing to see: only the background quad is drawn
    Camera3D camera;
    root.addChild(camera);
    std::vector<uint32_t> words(1024);
    GeometryList list(words.data(), int(words.size()));
    ThreeDState registers;
    renderer_3d::ViewPoint view;
    view.size = VIEWPORT_SIZE;
    renderer_3d::build(root, list, registers, &view);
    list.finish(GxSwap{});
    GeometryEngine engine;
    engine.run(list);
    CHECK(engine.polygons().polygonCount == 1); // not left to the clear colour: a see-through texel otherwise
    CHECK((registers.clearColor >> 16 & 31) == 31);
    list.clear(); // the scene's own picture: no background quad
    renderer_3d::build(root, list, registers);
    list.finish(GxSwap{});
    engine.run(list);
    CHECK(engine.polygons().polygonCount == 0);
}

TEST(a_lone_tree_lays_out_the_empty_other_screen_for_the_viewport_recipe)
{
    // The editor's preview: a tree without a stage. The sub engine's standard plan has Image layers,
    // which the recipe can't give it; nothing is there, so every layer goes Off instead of a panic.
    host_platform::reset();
    restore2D();
    {
        SceneTree tree(Engine::Main);
        tree.loadScene(always.data);
        for (LayerRole role : screen_plan::current(Engine::Sub).roles)
            CHECK(role == LayerRole::Off);
        tree.unload();
    }
    restore2D();
}
