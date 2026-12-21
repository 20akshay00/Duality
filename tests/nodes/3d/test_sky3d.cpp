// Tests for Sky3D (G7): its meshes drawn around the camera, behind everything else, whatever their size,
// through the 3D renderer and the PC model of the 3D hardware.

#include "duality/core/color.h"
#include "duality/nodes/2d/effects/screen_environment.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/3d/sky3d.h"
#include "duality/nodes/servers/renderer_3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/pc/ds_display/geometry_engine.h"
#include "duality/platform/pc/ds_display/rendering_engine.h"
#include "duality/render/3d/mesh.h"
#include "tests/check.h"

#include <vector>

namespace {

// A camera at (5, 1, 7) seeing 10 m, looking along -z at a red box 3 m ahead. The sky is a blue box
// 100 m across (seen from inside), held by a Sky3D at the origin: far from the camera and far beyond
// its far plane.
struct SkyScene
{
    StandardMaterial3D boxLook, skyLook;
    Node root;
    ScreenEnvironment environment;
    Camera3D camera;
    MeshInstance3D box, dome;
    Sky3D sky;
    SceneTree tree;

    SkyScene()
    {
        boxLook.shadingMode = skyLook.shadingMode = ShadingMode::Unshaded;
        boxLook.albedoColor = Color(rgb15(31, 0, 0));
        skyLook.albedoColor = Color(rgb15(0, 0, 31));
        skyLook.cullMode = CullMode::Disabled;
        camera.position = {5, 1, 7};
        camera.zFar = 10;
        box.mesh = dome.mesh = Mesh::find("BoxMesh");
        box.materialOverride = &boxLook;
        box.position = {5, 1, 4};
        dome.materialOverride = &skyLook;
        dome.scale = {100, 100, 100};
        root.addChild(environment);
        root.addChild(camera);
        root.addChild(sky); // before the box in tree order: drawn first anyway
        sky.addChild(dome);
        root.addChild(box);
        tree.setRoot(root);
        tree.propagate();
    }
};

struct Drawn
{
    uint32_t words[8192];
    GeometryCall calls[64];
    GeometryList list{words, 8192, calls, 64};
    GeometryEngine geometry;
    ThreeDState registers;
    std::vector<uint8_t> texels = std::vector<uint8_t>(512 * 1024);
    std::vector<uint16_t> palettes = std::vector<uint16_t>(48 * 1024);
    RenderingEngine rendering;

    void draw(Node &root)
    {
        list.clear();
        const renderer_3d::Frame3D frame = renderer_3d::build(root, list, registers);
        GxSwap swap;
        swap.manualSort = frame.translucent;
        swap.wBuffer = frame.wBuffer;
        list.finish(swap);
        geometry.run(list);
        rendering.render(geometry.polygons(), registers, texels.data(), palettes.data());
    }
};

bool red(const ThreeDPixel &p) { return p.r > 50 && p.b == 0 && p.alpha == 31; }
bool blue(const ThreeDPixel &p) { return p.b > 50 && p.r == 0 && p.alpha == 31; }

} // namespace

TEST(sky_is_drawn_around_the_camera_behind_everything_whatever_its_size)
{
    static Drawn d;
    SkyScene s;
    d.draw(s.root);
    CHECK(red(d.rendering.pixel(128, 96)));  // the box in front of the sky
    CHECK(blue(d.rendering.pixel(10, 10)));  // the sky around it, 50 m away with a 10 m far plane
    CHECK(blue(d.rendering.pixel(245, 180)));
    CHECK(d.rendering.pixel(10, 10).depth > d.rendering.pixel(128, 96).depth);

    s.environment.wBuffer = true; // the depth is w: scaled by zFar, still behind
    d.draw(s.root);
    CHECK(red(d.rendering.pixel(128, 96)) && blue(d.rendering.pixel(10, 10)));

    s.root.removeChild(s.sky); // without it: the dome is never drawn (it lies beyond the far plane)
    s.tree.propagate();
    d.draw(s.root);
    CHECK(d.rendering.pixel(10, 10).alpha == 0);
}

TEST(sky_meshes_are_not_drawn_again_with_the_scene)
{
    static Drawn d;
    SkyScene s;
    d.draw(s.root);
    CHECK(d.list.callCount() == 2); // the dome once, the box once
    s.sky.visible = false;
    s.tree.propagate();
    d.draw(s.root);
    CHECK(d.list.callCount() == 1);
    CHECK(d.rendering.pixel(10, 10).alpha == 0);
}
