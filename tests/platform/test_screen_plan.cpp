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
} // namespace

TEST(the_standard_plan_lays_out_as_before)
{
    const VramLayout l = layoutVram(ScreenPlan::standard());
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
    const VramLayout l = layoutVram(plan(LayerRole::Debug, LayerRole::Labels, LayerRole::Bitmap, LayerRole::Image));
    CHECK(l.ok());
    CHECK(l.bitmapBase[2] == 4);                   // 64-128 KB
    CHECK(l.mapBase[3] == 4);                      // the image's map in block 0
    CHECK(l.poolBase == 3 && l.poolTiles == 256);  // what's left: 48-64 KB
    // Without the labels, the pool grows.
    const VramLayout m = layoutVram(plan(LayerRole::Debug, LayerRole::Off, LayerRole::Bitmap, LayerRole::Image));
    CHECK(m.ok() && m.poolBase == 1 && m.poolTiles == 768);
}

TEST(two_bitmaps_need_the_text_layers_off)
{
    CHECK(!layoutVram(plan(LayerRole::Debug, LayerRole::Labels, LayerRole::Bitmap, LayerRole::Bitmap)).ok());
    const VramLayout l = layoutVram(plan(LayerRole::Off, LayerRole::Off, LayerRole::Bitmap, LayerRole::Bitmap));
    CHECK(l.ok() && l.bitmapBase[2] == 4 && l.bitmapBase[3] == 0 && l.poolTiles == 0);
}

TEST(plans_that_break_the_rules_are_refused)
{
    CHECK(!layoutVram(plan(LayerRole::Image, LayerRole::Labels, LayerRole::Off, LayerRole::Off)).ok()); // BG0 can't turn
    CHECK(!layoutVram(plan(LayerRole::Debug, LayerRole::Labels, LayerRole::Labels, LayerRole::Off)).ok());
    CHECK(!layoutVram(plan(LayerRole::Labels, LayerRole::Labels, LayerRole::Off, LayerRole::Off)).ok());
    ScreenPlan unnamed = plan(LayerRole::Debug, LayerRole::Labels, LayerRole::Image, LayerRole::Off);
    unnamed.names[2] = 0;
    CHECK(!layoutVram(unnamed).ok());
    ScreenPlan twins = plan(LayerRole::Debug, LayerRole::Labels, LayerRole::Image, LayerRole::Image);
    twins.names[3] = twins.names[2];
    CHECK(!layoutVram(twins).ok());
    // Nothing on: fine, and nothing placed.
    const VramLayout off = layoutVram(plan(LayerRole::Off, LayerRole::Off, LayerRole::Off, LayerRole::Off));
    CHECK(off.ok() && off.poolTiles == 0);
}
