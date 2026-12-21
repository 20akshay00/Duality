// Tests for RearPlane3D (3D-18): what it writes into texture slots 2 and 3, when it writes again, and a
// whole frame through the PC model of the 3D hardware, where a box passes in front of and behind it.

#include "duality/core/color.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/3d/rear_plane3d.h"
#include "duality/nodes/servers/renderer_3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/three_d/gx_command.h"
#include "duality/platform/pc/ds_display/geometry_engine.h"
#include "duality/platform/pc/ds_display/rendering_engine.h"
#include "duality/platform/three_d/texture_memory.h"
#include "duality/render/3d/mesh.h"
#include "duality/render/textures/screen_plan_change.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <vector>

namespace {

void useAllVram()
{
    host_platform::reset();
    // 3DAllVram leaves the 2D engines little background memory: no labels on either.
    ScreenPlan main, sub;
    main.roles[1] = main.roles[2] = main.roles[3] = LayerRole::Off;
    sub.roles[1] = sub.roles[2] = sub.roles[3] = LayerRole::Off;
    main.roles[0] = LayerRole::ThreeD;
    screen_plan::change(VramRecipe::allVram3D(), main, sub);
}
void restore2D() { screen_plan::change(VramRecipe::twoD(), ScreenPlan::standard(), ScreenPlan::standard()); }

constexpr uint16_t RED = 0x801F; // opaque (bit 15)

// 8 x 8 Direct: column 0 opaque red, the rest see-through.
uint8_t directTexels[8 * 8 * 2] = {};
const Texture3DData PICTURE{TexelFormat::Direct, 8, 8, 8, 8, false, 0, nullptr, directTexels, nullptr};
// 8 x 8 depth map: row y has grey 255 * y / 7 (row 0 black, row 7 white).
uint8_t greyTexels[8 * 8] = {};
const Texture3DData DEPTHS{TexelFormat::Palette256, 8, 8, 8, 8, false, 0, nullptr, greyTexels, nullptr};

TextureData only3D(const Texture3DData *t)
{
    TextureData d{};
    d.kind = TextureKind::Only3D;
    d.width = t->width;
    d.height = t->height;
    d.frameCount = 1;
    d.texture3D = t;
    return d;
}
const TextureData PICTURE_DATA = only3D(&PICTURE), DEPTHS_DATA = only3D(&DEPTHS);
Texture picture = Texture::fromData("test/rear_picture", PICTURE_DATA);
Texture depths = Texture::fromData("test/rear_depths", DEPTHS_DATA);

void fillTextures()
{
    for (int y = 0; y < 8; y++)
    {
        directTexels[y * 16] = RED & 0xFF;
        directTexels[y * 16 + 1] = RED >> 8;
        for (int x = 0; x < 8; x++)
            greyTexels[y * 8 + x] = uint8_t(255 * y / 7);
    }
}

// The halfword written at (x, y) of rear plane bitmap `slot` (2 colours, 3 depths); -1 if never written.
int written(int slot, int x, int y)
{
    const auto &bytes = host_platform::counters().textureBytes;
    const int32_t at = slot * TEXTURE_SLOT_BYTES + (y * 256 + x) * 2;
    const auto lo = bytes.find(at), hi = bytes.find(at + 1);
    return lo == bytes.end() || hi == bytes.end() ? -1 : lo->second | hi->second << 8;
}

DepthRange range(fx12 zNear, fx12 zFar)
{
    DepthRange r;
    r.zNear = zNear;
    r.zFar = zFar;
    return r;
}

} // namespace

TEST(rear_plane_writes_its_picture_repeated_and_depths_in_metres)
{
    fillTextures();
    useAllVram();
    RearPlane3D plane;
    CHECK(!plane.write(range(1, 11), false)); // no texture: nothing shown
    plane.texture = &picture;
    plane.depthMap = &depths;
    CHECK(plane.write(range(1, 11), false));
    CHECK(written(2, 0, 0) == RED && written(2, 1, 0) == 0 && written(2, 8, 5) == RED && written(2, 255, 255) == 0);
    const DepthRange r = range(1, 11);
    CHECK(written(3, 0, 0) == fog_table::depthAt(1, r));   // black: zNear
    CHECK(written(3, 3, 7) == fog_table::depthAt(11, r));  // white: zFar
    CHECK(written(3, 9, 8) == fog_table::depthAt(1, r));   // repeats every 8 rows
    CHECK(written(3, 0, 1) > written(3, 0, 0) && written(3, 0, 2) > written(3, 0, 1));

    plane.depthMap = nullptr; // one depth everywhere, with fog
    plane.depth = 6;
    CHECK(plane.write(r, true));
    CHECK(written(3, 0, 0) == (fog_table::depthAt(6, r) | 0x8000) && written(3, 200, 100) == written(3, 0, 0));
    restore2D();
}

TEST(rear_plane_writes_again_only_when_its_sources_change)
{
    fillTextures();
    useAllVram();
    RearPlane3D plane;
    plane.texture = &picture;
    plane.write(range(1, 11), false);
    host_platform::counters().textureBytes.clear();
    plane.scrollX = 40; // scrolling is a register, not a rewrite
    CHECK(plane.write(range(1, 11), false) && host_platform::counters().textureBytes.empty());
    CHECK(plane.hardwareOffset() == 40);
    CHECK(plane.write(range(1, 20), false) && written(2, 0, 0) == RED); // the camera's zFar changed
    host_platform::counters().textureBytes.clear();
    restore2D(); // a recipe change and back: the slots must be taken and written again
    useAllVram();
    CHECK(plane.write(range(1, 20), false) && written(2, 0, 0) == RED);
    restore2D();
}

TEST(rear_plane_gives_its_slots_back_when_it_leaves_the_tree)
{
    fillTextures();
    useAllVram();
    Node root;
    RearPlane3D plane;
    plane.texture = &picture;
    root.addChild(plane);
    SceneTree tree;
    tree.setRoot(root);
    tree.propagate();
    plane.write(range(1, 11), false);
    CHECK(!textures_3d::memory().allocateSlot(2).valid()); // taken
    root.removeChild(plane);
    tree.propagate();
    CHECK(textures_3d::memory().allocateSlot(2).valid());
    restore2D();
}

TEST(rear_plane_hides_a_box_behind_it_and_not_one_in_front)
{
    // A camera at the origin looking down -z; the red backdrop 5 m away; a green box 3 m or 8 m away.
    fillTextures();
    useAllVram();
    StandardMaterial3D green;
    green.shadingMode = ShadingMode::Unshaded;
    green.albedoColor = Color(rgb15(0, 31, 0));
    Node root;
    Camera3D camera;
    camera.zNear = fx12(1) / 2;
    camera.zFar = 20;
    MeshInstance3D box;
    box.mesh = Mesh::find("BoxMesh");
    box.materialOverride = &green;
    RearPlane3D plane;
    plane.depth = 5;
    // A plain red picture: every column opaque.
    static uint8_t allRed[8 * 8 * 2];
    for (int i = 0; i < 64; i++)
    {
        allRed[i * 2] = RED & 0xFF;
        allRed[i * 2 + 1] = RED >> 8;
    }
    static const Texture3DData RED_PICTURE{TexelFormat::Direct, 8, 8, 8, 8, false, 0, nullptr, allRed, nullptr};
    static const TextureData RED_DATA = only3D(&RED_PICTURE);
    static Texture redPicture = Texture::fromData("test/rear_red", RED_DATA);
    plane.texture = &redPicture;
    root.addChild(camera);
    root.addChild(plane);
    root.addChild(box);
    SceneTree tree;
    tree.setRoot(root);

    static uint32_t words[8192];
    static GeometryCall calls[64];
    GeometryList list{words, 8192, calls, 64};
    static GeometryEngine geometry;
    static RenderingEngine rendering;
    std::vector<uint8_t> texels(4 * TEXTURE_SLOT_BYTES);
    std::vector<uint16_t> palettes(48 * 1024);
    auto centre = [&](fx12 z) {
        box.position = {0, 0, z};
        tree.propagate();
        list.clear();
        ThreeDState registers;
        renderer_3d::build(root, list, registers);
        CHECK(registers.control & gx_control::REAR_PLANE_BITMAP);
        list.finish(GxSwap{});
        geometry.run(list);
        for (const auto &[at, value] : host_platform::counters().textureBytes)
            texels[size_t(at)] = value;
        rendering.render(geometry.polygons(), registers, texels.data(), palettes.data());
        return rendering.pixel(128, 96);
    };
    const ThreeDPixel near = centre(-3), far = centre(-8);
    CHECK(near.g > 60 && near.r == 0); // the box, in front
    CHECK(far.r > 60 && far.g == 0);   // the backdrop, over the box behind it
    restore2D();
}
