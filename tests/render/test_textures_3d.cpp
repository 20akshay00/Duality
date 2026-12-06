// The 3D textures in video memory (render/textures/textures_3d.h): the books follow the VRAM recipe, an
// upload copies texels and palette where the books say and encodes the parameters the commands
// take, and a recipe change makes earlier uploads stale.

#include "duality/platform/gx_command.h"
#include "duality/render/textures/screen_plan_change.h"
#include "duality/render/textures/textures_3d.h"
#include "tests/check.h"
#include "tests/host_platform.h"

namespace {
ScreenPlan threeDPlan()
{
    ScreenPlan p;
    p.roles[0] = LayerRole::ThreeD;
    p.roles[2] = p.roles[3] = LayerRole::Off;
    return p;
}
void restore2D() { screen_plan::change(VramRecipe::twoD(), ScreenPlan::standard(), ScreenPlan::standard()); }

// An 8x8 Palette4 texture: 16 bytes of texels, 4 colours.
const uint8_t TEXELS[16] = {0x1B, 0xE4, 0x1B, 0xE4, 0x1B, 0xE4, 0x1B, 0xE4,
                            0x1B, 0xE4, 0x1B, 0xE4, 0x1B, 0xE4, 0x1B, 0xE4};
const uint16_t COLOURS[4] = {0x0000, 0x001F, 0x03E0, 0x7C00};
const Texture3DData CHECKER{TexelFormat::Palette4, 8, 8, 8, 8, true, 4, COLOURS, TEXELS, nullptr};
} // namespace

TEST(textures_3d_need_a_3d_recipe)
{
    host_platform::reset();
    restore2D();
    CHECK(textures_3d::memory().slotMask() == 0);
    CHECK_PANICS(textures_3d::upload(CHECKER));
}

TEST(textures_3d_upload_where_the_books_say)
{
    host_platform::reset();
    restore2D();
    screen_plan::change(VramRecipe::threeD(), threeDPlan(), ScreenPlan::standard());
    UploadedTexture3D t = textures_3d::upload(CHECKER);
    CHECK(t.valid() && t.current());
    const auto &c = host_platform::counters();
    CHECK(int(c.textureBytes.size()) == 16);
    CHECK(c.textureBytes.at(t.texels.texelOffset) == 0x1B);
    CHECK(c.texturePalette.at(t.paletteOffset + 2) == 0x001F);
    CHECK((t.imageParameter & 0xFFFF) == uint32_t(t.texels.texelOffset / 8));
    CHECK(((t.imageParameter >> 26) & 7) == uint32_t(TexelFormat::Palette4));
    CHECK(((t.imageParameter >> 29) & 1) == 1); // colour 0 transparent
    CHECK(t.paletteParameter == gxPaletteBase(t.paletteOffset, uint8_t(TexelFormat::Palette4)));
    CHECK(textures_3d::memory().texelBytesTaken() == 16);

    // Frame 1 starts 16 bytes (two 8-byte steps) on.
    CHECK(textures_3d::frameParameter(t, CHECKER, 1) == t.imageParameter + 2);

    textures_3d::release(t);
    CHECK(!t.valid() && textures_3d::memory().texelBytesTaken() == 0);

    // A recipe change empties the books: an earlier upload is stale, and releasing it is harmless.
    UploadedTexture3D old = textures_3d::upload(CHECKER);
    screen_plan::change(VramRecipe::bigTextures3D(), threeDPlan(), ScreenPlan::standard());
    CHECK(old.valid() && !old.current());
    CHECK(textures_3d::memory().texelBytesTaken() == 0);
    textures_3d::release(old);
    CHECK(textures_3d::memory().texelBytesTaken() == 0);
    restore2D();
}
