// Tests for shadow volumes (3D-18): the material flag's two passes (nodes/servers/renderer_3d.cpp), the
// ShadowVolume3D node's polygon ID, and a whole frame through the PC model of the 3D hardware.

#include "duality/core/color.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/3d/shadow_volume3d.h"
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

int polygonMode(uint32_t attributes) { return int(attributes >> 4) & 3; }
int polygonId(uint32_t attributes) { return int(attributes >> 24) & 63; }
bool drawsFront(uint32_t attributes) { return attributes >> 7 & 1; }
bool drawsBack(uint32_t attributes) { return attributes >> 6 & 1; }

// A camera 4 m above a white floor (ID 2), looking straight down; a red box (ID 5) 1 m up, and under it a
// shadow volume 3 m across reaching from y = -1 to 1, through the floor.
struct ShadowScene
{
    StandardMaterial3D floorLook, boxLook;
    Node root;
    Camera3D camera;
    MeshInstance3D floor, box;
    ShadowVolume3D shadow;
    SceneTree tree;

    ShadowScene()
    {
        floorLook.shadingMode = boxLook.shadingMode = ShadingMode::Unshaded;
        floorLook.polygonId = 2;
        boxLook.albedoColor = Color(rgb15(31, 0, 0));
        boxLook.polygonId = 5;
        camera.position = {0, 4, 0};
        camera.rotation.x = -8192; // a quarter turn: -z points down
        floor.mesh = Mesh::find("PlaneMesh");
        floor.materialOverride = &floorLook;
        floor.scale = {6, 1, 6};
        box.mesh = Mesh::find("BoxMesh");
        box.materialOverride = &boxLook;
        box.position = {0, 1, 0};
        shadow.position = {0, -1, 0};
        shadow.scale = {3, 1, 3};
        root.addChild(camera);
        root.addChild(floor);
        root.addChild(box);
        box.addChild(shadow);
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
    renderer_3d::Frame3D frame;
    std::vector<uint8_t> texels = std::vector<uint8_t>(512 * 1024);
    std::vector<uint16_t> palettes = std::vector<uint16_t>(48 * 1024);
    RenderingEngine rendering;

    const PolygonList &draw(Node &root)
    {
        list.clear();
        frame = renderer_3d::build(root, list, registers);
        GxSwap swap;
        swap.manualSort = frame.translucent; // as SceneStage does
        list.finish(swap);
        geometry.run(list);
        return geometry.polygons();
    }
    const ThreeDPixel &pixel(int x, int y)
    {
        rendering.render(geometry.polygons(), registers, texels.data(), palettes.data());
        return rendering.pixel(x, y);
    }
};

} // namespace

TEST(shadow_material_takes_a_see_through_shadow_polygon)
{
    StandardMaterial3D m;
    m.shadowVolume = true;
    m.albedoColor = Color(rgb15(1, 2, 3)); // opaque: still sent see-through
    const renderer_3d::MeshLook look = renderer_3d::meshLook(m, 0b1111, renderer_3d::ShadeTable::None, 0, {}, {});
    CHECK(look.drawn && !look.textured);
    CHECK(look.attributes.mode == GxPolygonMode::Shadow && look.attributes.alpha == 30);
    CHECK(look.attributes.id == 1); // 0 would be a mask
    CHECK(look.attributes.lights == 0 && look.diffuseAsColor && look.diffuse == rgb15(1, 2, 3));
    CHECK(look.attributes.front && !look.attributes.back);
    m.polygonId = 9;
    CHECK(renderer_3d::meshLook(m, 0, renderer_3d::ShadeTable::None, 0, {}, {}).attributes.id == 9);
}

TEST(shadow_volume_takes_its_parent_meshs_polygon_id)
{
    StandardMaterial3D caster;
    caster.polygonId = 7;
    MeshInstance3D parent;
    parent.materialOverride = &caster;
    ShadowVolume3D volume;
    CHECK(volume.material().polygonId == 1); // no parent
    CHECK(volume.material().shadowVolume && volume.volumeMesh() == Mesh::find("CylinderMesh"));
    parent.addChild(volume);
    CHECK(volume.material().polygonId == 7);
    caster.polygonId = 0;
    CHECK(volume.material().polygonId == 1);
    volume.shadowColor = Color(rgb15(4, 0, 0), 64);
    CHECK(volume.material().albedoColor == volume.shadowColor);
}

TEST(shadow_volume_sends_the_mask_then_the_shadow_after_the_solid_meshes)
{
    static Drawn d;
    ShadowScene s;
    const PolygonList &kept = d.draw(s.root);
    CHECK(d.frame.translucent); // manual sorting: the mask must come before its shadow
    CHECK(d.list.callCount() == 4); // floor, box, the volume twice
    int solid = 0, masks = 0, shadows = 0;
    bool order = true;
    for (int i = 0; i < kept.polygonCount; i++)
    {
        const uint32_t a = kept.polygons[i].attributes;
        if (polygonMode(a) != 3)
        {
            order = order && masks == 0 && shadows == 0;
            solid++;
        }
        else if (polygonId(a) == 0)
        {
            order = order && shadows == 0 && drawsBack(a) && !drawsFront(a);
            masks++;
        }
        else
        {
            order = order && polygonId(a) == 5 && drawsFront(a) && !drawsBack(a);
            shadows++;
        }
    }
    CHECK(order && solid > 0 && masks > 0 && shadows > 0);
}

TEST(shadow_volume_darkens_the_floor_inside_it_and_not_its_caster)
{
    // Seen from 4 m, 1 m of floor is about 31 pixels; the box's top (2.5 m away) about 25 pixels from the
    // centre, the volume's edge on the floor (1.5 m) about 47.
    static Drawn d;
    ShadowScene s;
    d.draw(s.root);
    const ThreeDPixel lit = d.pixel(128 + 70, 96);
    const ThreeDPixel shaded = d.pixel(128 + 38, 96);
    const ThreeDPixel caster = d.pixel(128, 96);
    CHECK(lit.r > 60 && lit.g > 60);
    CHECK(shaded.r < 40 && shaded.r > 20 && shaded.g == shaded.r); // about half way to black
    CHECK(caster.r > 60 && caster.g == 0);                         // red, not darkened

    s.box.removeChild(s.shadow); // without the volume the same floor pixel is lit
    s.tree.propagate();
    d.draw(s.root);
    CHECK(d.pixel(128 + 38, 96).r > 60);
}
