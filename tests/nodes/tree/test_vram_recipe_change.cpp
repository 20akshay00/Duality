// VRAM recipes at run time (platform/vram_recipe.h, render/textures/screen_plan_change.h): scene files
// carry their recipe (or the project's); the main engine's scene decides it; a change maps the
// banks anew and every sprite texture in use uploads again; SceneStage::setVramRecipe changes it
// for a while.

#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/asset_pipeline/scenes/scene_writer.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/tree/scene_stage.h"
#include "duality/render/textures/screen_plan_change.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <vector>

namespace {

// A plan the 3D recipe allows on the main engine (no Image layers there).
ScreenPlan threeDPlan()
{
    ScreenPlan p;
    p.roles[0] = LayerRole::ThreeD;
    p.roles[2] = p.roles[3] = LayerRole::Off;
    return p;
}

struct RecipeScene
{
    std::vector<uint8_t> bytes;
    SceneData data;
    RecipeScene(const char *name, SceneSettings settings) : data{name, nullptr, 0}
    {
        SceneWriter w;
        w.setSettings(settings);
        w.addNode("Node2D", "Root");
        bytes = w.bytes();
        data.bytes = bytes.data();
        data.size = uint32_t(bytes.size());
    }
};

const RecipeScene world3D("recipe_world", {SceneLayout::Single, Screen::Top, threeDPlan(), VramRecipe::threeD()});
const RecipeScene menu2D("recipe_menu", {SceneLayout::Single, Screen::Bottom});

void drawNothing(Canvas &) {}
Texture spriteTexture = Texture::procedural("test/recipe_sprite", 8, 8, drawNothing); // 8bpp

// Back to the 2D recipe and standard plans, as other tests expect.
void restore2D() { screen_plan::change(VramRecipe::twoD(), ScreenPlan::standard(), ScreenPlan::standard()); }

const char *SCENE_3D = R"({ "vramRecipe": "3D", "screenPlan": { "BG0": "3D", "BG2": "Bitmap Paint", "BG3": "Off" },
    "nodes": [ { "name": "Root", "type": "Node2D" } ] })";

} // namespace

TEST(scene_files_carry_their_vram_recipe)
{
    ConvertResult r = convertScene(SCENE_3D);
    CHECK(r.ok());
    SceneData data{"recipe_file", r.bytes.data(), uint32_t(r.bytes.size())};
    CHECK(sceneSettings(data).recipe == VramRecipe::threeD());
    CHECK(sceneSettings(data).plan.roles[0] == LayerRole::ThreeD);

    // Without one: the project's (the 2D one by default).
    ConvertResult plain = convertScene(R"({ "nodes": [ { "name": "Root", "type": "Node2D" } ] })");
    SceneData plainData{"recipe_plain", plain.bytes.data(), uint32_t(plain.bytes.size())};
    CHECK(sceneSettings(plainData).recipe == VramRecipe::twoD());

    // A game's own recipe, written as banks.
    ConvertResult own = convertScene(R"({ "vramRecipe": { "A": "MainSprites", "B": "MainBg", "C": "SubBg",
        "D": "Textures 3", "F": "TexturePalettes", "H": "SubBgExtPalettes", "G": "MainBgExtPalettes 1" },
        "screenPlan": { "BG0": "3D" }, "nodes": [ { "name": "Root", "type": "Node2D" } ] })");
    CHECK(own.ok());
    SceneData ownData{"recipe_own", own.bytes.data(), uint32_t(own.bytes.size())};
    CHECK(sceneSettings(ownData).recipe.banks[3] == (BankSetting{BankUse::Textures, 3}));
}

TEST(a_scene_whose_plan_does_not_fit_its_recipe_is_an_error)
{
    // The standard plan's Image layers need extended palettes the 3D recipe gives only the sub engine.
    ConvertResult r = convertScene(R"({ "vramRecipe": "3D", "nodes": [ { "name": "Root", "type": "Node2D" } ] })");
    CHECK(!r.ok());
    // A bottom Single scene is checked on the sub engine, which keeps them.
    CHECK(convertScene(R"({ "layout": "Single", "screen": "Bottom", "vramRecipe": "3D",
        "nodes": [ { "name": "Root", "type": "Node2D" } ] })")
              .ok());
    CHECK(!convertScene(R"({ "vramRecipe": "4D", "nodes": [ { "name": "Root", "type": "Node2D" } ] })").ok());
    CHECK(!convertScene(R"({ "vramRecipe": { "C": "MainSprites" }, "nodes": [ { "name": "Root", "type": "Node2D" } ] })")
               .ok());
}

TEST(a_recipe_change_uploads_the_sprites_again)
{
    host_platform::reset();
    restore2D();
    spriteTexture.acquire(Engine::Main);
    spriteTexture.acquire(Engine::Sub);
    const int uploads = host_platform::counters().uploads[0];
    const uint32_t generation = screen_plan::recipeGeneration();

    screen_plan::change(VramRecipe::threeD(), threeDPlan(), ScreenPlan::standard());
    CHECK(host_platform::counters().recipe == VramRecipe::threeD());
    CHECK(host_platform::counters().uploads[0] == uploads + 1); // its tiles again, in bank E
    CHECK(host_platform::counters().uploads[1] >= 2);
    CHECK(screen_plan::recipeGeneration() == generation + 1);
    CHECK(screen_plan::vram().engines[0].spriteBytes == 64 * 1024);

    // The same recipe again: nothing.
    screen_plan::change(VramRecipe::threeD(), threeDPlan(), ScreenPlan::standard());
    CHECK(screen_plan::recipeGeneration() == generation + 1);

    // A recipe with no extended sprite palettes on the main engine refuses its 8bpp sprites.
    CHECK_PANICS(screen_plan::change(VramRecipe::bigTextures3D(), threeDPlan(), ScreenPlan::standard()));
    spriteTexture.release(Engine::Main);
    spriteTexture.release(Engine::Sub);
    restore2D();
}

TEST(the_main_engines_scene_decides_the_recipe)
{
    host_platform::reset();
    restore2D();
    {
        SceneStage stage;
        stage.loadScene(menu2D.data); // the sub engine's: no change
        CHECK(screen_plan::recipe() == VramRecipe::twoD());
        stage.loadScene(world3D.data); // the main engine's: its recipe
        CHECK(screen_plan::recipe() == VramRecipe::threeD());
        CHECK(screen_plan::current(Engine::Main) == threeDPlan());
        CHECK(screen_plan::current(Engine::Sub) == ScreenPlan::standard()); // the menu's, laid out again

        // For a while, another recipe (a cut: at the end of the frame); then the scene's own again.
        const VramRecipe twoD = VramRecipe::twoD();
        stage.setVramRecipe(&twoD);
        CHECK(screen_plan::recipe() == VramRecipe::threeD());
        stage.applyChanges();
        CHECK(screen_plan::recipe() == VramRecipe::twoD());
        stage.setVramRecipe(nullptr);
        stage.applyChanges();
        CHECK(screen_plan::recipe() == VramRecipe::threeD());
        stage.unload();
    }
    restore2D();
}

TEST(both_screens_changing_leave_before_the_new_recipe_applies)
{
    // A 3DDual pair (the bottom plan has the 3D picture on BG2), then a pair under a one-screen recipe in
    // the same frame (changeScenes): the main engine's new scene must not keep the leaving bottom scene's
    // plan, which the new recipe refuses (it panicked: "the 3D picture goes on BG0").
    host_platform::reset();
    restore2D();
    ScreenPlan dualBottom;
    dualBottom.roles[0] = dualBottom.roles[3] = LayerRole::Off;
    dualBottom.roles[2] = LayerRole::ThreeD;
    ScreenPlan labelsOnly;
    labelsOnly.roles[0] = labelsOnly.roles[2] = labelsOnly.roles[3] = LayerRole::Off;
    const RecipeScene dualTop("dual_top", {SceneLayout::Single, Screen::Top, threeDPlan(), VramRecipe::dual3D()});
    const RecipeScene dualBottomScene("dual_bottom",
                                      {SceneLayout::Single, Screen::Bottom, dualBottom, VramRecipe::dual3D()});
    const RecipeScene room("room", {SceneLayout::Single, Screen::Top, threeDPlan(), VramRecipe::viewport3D()});
    const RecipeScene caption("caption", {SceneLayout::Single, Screen::Bottom, labelsOnly, VramRecipe::viewport3D()});
    {
        SceneStage stage;
        stage.loadScene(dualTop.data);
        stage.loadScene(dualBottomScene.data);
        CHECK(screen_plan::recipe() == VramRecipe::dual3D());

        stage.changeScene(room.data, Screen::Top);
        stage.changeScene(caption.data, Screen::Bottom);
        stage.applyChanges();
        CHECK(screen_plan::recipe() == VramRecipe::viewport3D());
        CHECK(screen_plan::current(Engine::Sub) == labelsOnly);
        CHECK(stage.tree(Engine::Sub).root() != nullptr);
        stage.unload();
    }
    restore2D();
}

// A 3D game's plan (BG0 "3D") on both engines: the sub engine can't draw 3D, so its BG0 shows the debug
// text instead (frame times, printAt), which the plan would otherwise leave nowhere.
TEST(the_sub_engine_shows_debug_text_where_the_plan_puts_3d)
{
    screen_plan::change(VramRecipe::bigTextures3D(), threeDPlan(), threeDPlan());
    CHECK(screen_plan::current(Engine::Main).roles[0] == LayerRole::ThreeD);
    CHECK(screen_plan::current(Engine::Sub).roles[0] == LayerRole::Debug);
    const uint32_t before = screen_plan::generation(Engine::Sub);
    screen_plan::change(Engine::Sub, threeDPlan()); // the same plan again: no new layout
    CHECK(screen_plan::generation(Engine::Sub) == before);
    restore2D();
}
