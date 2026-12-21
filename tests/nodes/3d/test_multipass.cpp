// Multipass (3D-16, docs/learning/3d.html section 6b): with the 3DMultipass recipe SceneStage builds one
// list per two frames and hands it to the display as the left half, then the right half; the 3D nodes
// and raw users get the list only on the first frame of a pair.

#include "duality/asset_pipeline/scenes/scene_writer.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_stage.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/render/textures/screen_plan_change.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <vector>

namespace {

struct MultipassScene
{
    std::vector<uint8_t> bytes;
    SceneData data{"multipass", nullptr, 0};
    MultipassScene()
    {
        ScreenPlan plan; // 3D on BG0, BG2 left for the finished picture
        plan.roles[0] = LayerRole::ThreeD;
        plan.roles[2] = plan.roles[3] = LayerRole::Off;
        SceneWriter w;
        w.setSettings({SceneLayout::Single, Screen::Top, plan, VramRecipe::multipass3D()});
        const int root = w.addNode("Node3D", "Root");
        w.addNode("Camera3D", "Camera", root);
        bytes = w.bytes();
        data.bytes = bytes.data();
        data.size = uint32_t(bytes.size());
    }
};

void restore2D() { screen_plan::change(VramRecipe::twoD(), ScreenPlan::standard(), ScreenPlan::standard()); }

} // namespace

TEST(multipass_draws_one_list_as_two_halves)
{
    host_platform::reset();
    restore2D();
    {
        static const MultipassScene scene;
        SceneStage stage;
        stage.loadScene(scene.data);
        CHECK(screen_plan::vram().capture.multipass());
        Renderer renderer;
        DisplayState display;
        const ScreenLayout base;
        std::vector<ScreenHalf> halves;
        std::vector<bool> handedOut;
        int leftWords = 0;
        for (int i = 0; i < 4; i++)
        {
            stage.process();
            handedOut.push_back(stage.tree(Engine::Main).geometry() != nullptr);
            stage.render(renderer, base, display);
            halves.push_back(display.threeD.half);
            CHECK(display.threeD.geometry == &stage.geometry() && stage.geometry().finished());
            if (display.threeD.half == ScreenHalf::Left)
                leftWords = stage.geometry().wordCount();
            else
                CHECK(stage.geometry().wordCount() == leftWords); // the same list, not rebuilt
        }
        CHECK((halves == std::vector<ScreenHalf>{ScreenHalf::Left, ScreenHalf::Right, ScreenHalf::Left, ScreenHalf::Right}));
        CHECK((handedOut == std::vector<bool>{true, false, true, false}));
        stage.unload();
    }
    restore2D();
}
