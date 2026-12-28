// The screen plan's VRAM layout (platform/screen_plan.h): where each role's tiles, maps and
// bitmaps go in a screen's 128 KB, and plans that don't fit.

#include "duality/core/hash.h"
#include "duality/platform/screen_plan.h"
#include "tests/check.h"

#include <cstring>

namespace {
ScreenPlan plan(LayerRole bg0, LayerRole bg1, LayerRole bg2, LayerRole bg3)
{
    ScreenPlan p;
    p.roles[0] = bg0;
    p.roles[1] = bg1;
    p.roles[2] = bg2;
    p.roles[3] = bg3;
    p.names[2] = core::hashName("A");
    p.names[3] = core::hashName("B");
    return p;
}
// The main engine's memory with a recipe (the 2D one: 128 KB, every extended palette).
VramLayout layoutWith(const ScreenPlan &p, const VramRecipe &recipe, Engine engine = Engine::Main)
{
    return layoutVram(p, assignVram(recipe).engines[int(engine)]);
}
VramLayout layout2D(const ScreenPlan &p) { return layoutWith(p, VramRecipe::twoD()); }
} // namespace

TEST(the_standard_plan_lays_out_as_before)
{
    const VramLayout l = layout2D(ScreenPlan::standard());
    CHECK(l.ok());
    CHECK(l.tileBase[0] == 0 && l.mapBase[0] == 2); // debug: font at 0, map at 4 KB
    CHECK(l.tileBase[1] == 1 && l.mapBase[1] == 3); // labels: tiles at 16 KB, map at 6 KB
    CHECK(l.mapBase[2] == 4 && l.mapBase[3] == 24); // image maps at 8 KB and 48 KB
    CHECK(l.poolBase == 4 && l.poolTiles == 1024);  // the pool: 64-128 KB
    CHECK(l.tileBase[2] == 4 && l.tileBase[3] == 4);
    CHECK(ScreenPlan::standard().layerNamed(core::hashName("Back")) == 3);
}

TEST(a_bitmap_takes_64_kb_and_the_pool_shrinks)
{
    const VramLayout l = layout2D(plan(LayerRole::Debug, LayerRole::Labels, LayerRole::Bitmap, LayerRole::Image));
    CHECK(l.ok());
    CHECK(l.bitmapBase[2] == 4);                   // 64-128 KB
    CHECK(l.mapBase[3] == 4);                      // the image's map in block 0
    CHECK(l.poolBase == 3 && l.poolTiles == 256);  // what's left: 48-64 KB
    // Without the labels, the pool grows.
    const VramLayout m = layout2D(plan(LayerRole::Debug, LayerRole::Off, LayerRole::Bitmap, LayerRole::Image));
    CHECK(m.ok() && m.poolBase == 1 && m.poolTiles == 768);
}

TEST(two_bitmaps_need_the_text_layers_off)
{
    CHECK(!layout2D(plan(LayerRole::Debug, LayerRole::Labels, LayerRole::Bitmap, LayerRole::Bitmap)).ok());
    const VramLayout l = layout2D(plan(LayerRole::Off, LayerRole::Off, LayerRole::Bitmap, LayerRole::Bitmap));
    CHECK(l.ok() && l.bitmapBase[2] == 4 && l.bitmapBase[3] == 0 && l.poolTiles == 0);
}

TEST(the_cameras_picture_takes_96_kb_of_the_main_engine)
{
    const VramLayout l = layout2D(plan(LayerRole::Debug, LayerRole::Off, LayerRole::Image, LayerRole::Camera));
    CHECK(l.ok());
    CHECK(l.bitmapBase[3] == 2);                  // 32-128 KB: its rows past the 192nd fall outside
    CHECK(l.mapBase[2] == 4 && l.poolBase == 1 && l.poolTiles == 256);
    CHECK(layoutWith(plan(LayerRole::ThreeD, LayerRole::Off, LayerRole::Off, LayerRole::Camera), VramRecipe::threeD()).ok());

    const ScreenPlan labels = plan(LayerRole::ThreeD, LayerRole::Labels, LayerRole::Off, LayerRole::Camera);
    CHECK(!layout2D(labels).ok());
    CHECK(!layout2D(plan(LayerRole::Off, LayerRole::Off, LayerRole::Bitmap, LayerRole::Camera)).ok());
    CHECK(!layout2D(plan(LayerRole::Off, LayerRole::Off, LayerRole::Camera, LayerRole::Camera)).ok());
    CHECK(!layout2D(plan(LayerRole::Off, LayerRole::Camera, LayerRole::Off, LayerRole::Off)).ok());
    CHECK(!layoutWith(plan(LayerRole::ThreeD, LayerRole::Off, LayerRole::Off, LayerRole::Camera), VramRecipe::dual3D()).ok());

    // The sub engine has none: Off, so the labels stay.
    CHECK(labels.onSubEngine().roles[3] == LayerRole::Off);
    const VramLayout sub = layoutWith(labels, VramRecipe::twoD(), Engine::Sub);
    CHECK(sub.ok() && sub.bitmapBase[3] == -1 && sub.tileBase[1] == 1);
}

TEST(plans_that_break_the_rules_are_refused)
{
    CHECK(!layout2D(plan(LayerRole::Image, LayerRole::Labels, LayerRole::Off, LayerRole::Off)).ok()); // BG0 can't turn
    CHECK(!layout2D(plan(LayerRole::Debug, LayerRole::Labels, LayerRole::Labels, LayerRole::Off)).ok());
    CHECK(!layout2D(plan(LayerRole::Labels, LayerRole::Labels, LayerRole::Off, LayerRole::Off)).ok());
    ScreenPlan unnamed = plan(LayerRole::Debug, LayerRole::Labels, LayerRole::Image, LayerRole::Off);
    unnamed.names[2] = 0;
    CHECK(!layout2D(unnamed).ok());
    ScreenPlan twins = plan(LayerRole::Debug, LayerRole::Labels, LayerRole::Image, LayerRole::Image);
    twins.names[3] = twins.names[2];
    CHECK(!layout2D(twins).ok());
    // Nothing on: fine, and nothing placed.
    const VramLayout off = layout2D(plan(LayerRole::Off, LayerRole::Off, LayerRole::Off, LayerRole::Off));
    CHECK(off.ok() && off.poolTiles == 0);
}

// --- With the 3D recipes (platform/vram_recipe.h) ---------------------------------------------

TEST(the_3d_recipe_takes_image_layers_from_the_main_screen_only)
{
    const VramRecipe r = VramRecipe::threeD();
    CHECK(!layoutWith(ScreenPlan::standard(), r).ok()); // no extended background palettes on the main engine
    CHECK(layoutWith(ScreenPlan::standard(), r, Engine::Sub).ok());
    const VramLayout l = layoutWith(plan(LayerRole::ThreeD, LayerRole::Labels, LayerRole::Bitmap, LayerRole::Off), r);
    CHECK(l.ok() && l.tileBase[0] == -1 && l.mapBase[0] == -1); // 3D costs no background memory
    CHECK(l.bitmapBase[2] == 4);
}

TEST(the_3d_picture_goes_on_bg0_and_is_off_on_the_sub_engine)
{
    const VramRecipe r = VramRecipe::threeD();
    CHECK(!layoutWith(plan(LayerRole::Off, LayerRole::Off, LayerRole::ThreeD, LayerRole::Off), r).ok());
    CHECK(layoutWith(plan(LayerRole::ThreeD, LayerRole::Labels, LayerRole::Off, LayerRole::Off), r, Engine::Sub).ok());
}

TEST(on_the_sub_engine_3d_on_bg0_becomes_the_debug_text)
{
    const ScreenPlan threeD = plan(LayerRole::ThreeD, LayerRole::Labels, LayerRole::Off, LayerRole::Off);
    CHECK(threeD.onSubEngine().roles[0] == LayerRole::Debug);
    CHECK(layoutWith(threeD.onSubEngine(), VramRecipe::threeD(), Engine::Sub).ok());
    // BG1 has the debug text already: BG0 stays off (one debug layer at most).
    CHECK(plan(LayerRole::ThreeD, LayerRole::Debug, LayerRole::Off, LayerRole::Off).onSubEngine().roles[0] ==
          LayerRole::Off);
    const ScreenPlan standard = ScreenPlan::standard();
    CHECK(standard.onSubEngine() == standard);
}

TEST(smaller_background_memory_fits_less)
{
    // 3DBigTextures: the main engine has 64 KB (bank E).
    const VramRecipe big = VramRecipe::bigTextures3D();
    CHECK(layoutWith(plan(LayerRole::Debug, LayerRole::Labels, LayerRole::Off, LayerRole::Off), big).ok());
    CHECK(!layoutWith(plan(LayerRole::Debug, LayerRole::Off, LayerRole::Bitmap, LayerRole::Off), big).ok());
    const VramLayout bitmap = layoutWith(plan(LayerRole::ThreeD, LayerRole::Off, LayerRole::Bitmap, LayerRole::Off), big);
    CHECK(bitmap.ok() && bitmap.bitmapBase[2] == 0);
    // 3DAllVram: 16 KB on the main engine (debug text only), 32 KB on the sub engine.
    const VramRecipe all = VramRecipe::allVram3D();
    CHECK(layoutWith(plan(LayerRole::Debug, LayerRole::Off, LayerRole::Off, LayerRole::Off), all).ok());
    CHECK(!layoutWith(plan(LayerRole::Debug, LayerRole::Labels, LayerRole::Off, LayerRole::Off), all).ok());
    CHECK(!layoutWith(plan(LayerRole::Off, LayerRole::Labels, LayerRole::Off, LayerRole::Off), all, Engine::Sub).ok());
    CHECK(!layoutWith(plan(LayerRole::Debug, LayerRole::Off, LayerRole::Image, LayerRole::Off), all, Engine::Sub).ok());
}

TEST(no_background_memory_allows_only_off_and_3d)
{
    VramRecipe r = VramRecipe::twoD();
    r.banks[1] = BankSetting{BankUse::Off, 0}; // bank B: the main engine's backgrounds
    CHECK(!layoutWith(plan(LayerRole::Debug, LayerRole::Off, LayerRole::Off, LayerRole::Off), r).ok());
    CHECK(layoutWith(plan(LayerRole::ThreeD, LayerRole::Off, LayerRole::Off, LayerRole::Off), r).ok());
}

TEST(dual_3d_reserves_bg2_and_places_the_sub_engines_line)
{
    const VramAssignment v = assignVram(VramRecipe::dual3D());
    const EngineVram &main = v.engines[int(Engine::Main)], &sub = v.engines[int(Engine::Sub)];
    // The main engine: 3D on BG0 as ever, BG2 Off (the capture shows there).
    CHECK(layoutVram(plan(LayerRole::ThreeD, LayerRole::Labels, LayerRole::Off, LayerRole::Off), main).ok());
    CHECK(std::strcmp(layoutVram(plan(LayerRole::ThreeD, LayerRole::Labels, LayerRole::Bitmap, LayerRole::Off), main)
                          .problem,
                      "with dual-screen 3D, BG2 shows this screen's 3D picture on every other frame: set BG2 Off") == 0);
    // The sub engine: 3D on BG2; its line in block 0's room for an Image map (none: no extended palettes),
    // or the first free block when block 0 holds nothing.
    VramLayout l = layoutVram(plan(LayerRole::Debug, LayerRole::Labels, LayerRole::ThreeD, LayerRole::Off), sub);
    CHECK(l.ok() && l.threeDLineOffset == 8 * 1024);
    l = layoutVram(plan(LayerRole::Off, LayerRole::Off, LayerRole::ThreeD, LayerRole::Off), sub);
    CHECK(l.ok() && l.threeDLineOffset == 0);
    l = layoutVram(plan(LayerRole::Off, LayerRole::Off, LayerRole::ThreeD, LayerRole::Bitmap), sub);
    CHECK(!l.ok()); // a 64 KB bitmap doesn't fit in 48 KB
    // Without dual-screen 3D, BG2 can't be 3D.
    CHECK(std::strcmp(layoutVram(plan(LayerRole::Off, LayerRole::Off, LayerRole::ThreeD, LayerRole::Off),
                                 assignVram(VramRecipe::threeD()).engines[int(Engine::Sub)])
                          .problem,
                      "the 3D picture goes on BG0") == 0);
}
