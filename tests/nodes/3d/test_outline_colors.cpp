// Tests for outline colours (3D-18 part 2): a material's outlineColor takes a group of 8 polygon IDs and
// its EDGE_COLOR entry (nodes/servers/renderer_3d.cpp, OutlineGroups); a shadow volume follows its caster.

#include "duality/core/color.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/3d/shadow_volume3d.h"
#include "duality/nodes/servers/renderer_3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/pc/ds_display/geometry_engine.h"
#include "duality/render/3d/mesh.h"
#include "tests/check.h"

namespace {

constexpr int MESHES = 10;

int polygonId(uint32_t attributes) { return int(attributes >> 24) & 63; }

// A camera at the origin looking down -z, and boxes in a row 5 m in front of it, each with its own material.
struct OutlineScene
{
    StandardMaterial3D looks[MESHES];
    Node root;
    Camera3D camera;
    MeshInstance3D boxes[MESHES];
    SceneTree tree;

    explicit OutlineScene(int count)
    {
        root.addChild(camera);
        for (int i = 0; i < count; i++)
        {
            looks[i].shadingMode = ShadingMode::Unshaded;
            boxes[i].mesh = Mesh::find("BoxMesh");
            boxes[i].materialOverride = &looks[i];
            boxes[i].position = {fx12(i - count / 2) / 2, 0, -5};
            boxes[i].scale = {fx12(1) / 4, fx12(1) / 4, fx12(1) / 4};
            root.addChild(boxes[i]);
        }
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

    void draw(Node &root)
    {
        list.clear();
        frame = renderer_3d::build(root, list, registers);
        GxSwap swap;
        swap.manualSort = frame.translucent;
        list.finish(swap);
        geometry.run(list);
    }
    // How many of the kept polygons carry this ID.
    int polygonsWithId(int id)
    {
        const PolygonList &kept = geometry.polygons();
        int seen = 0;
        for (int i = 0; i < kept.polygonCount; i++)
            seen += polygonId(kept.polygons[i].attributes) == id;
        return seen;
    }
};

} // namespace

TEST(outline_colours_take_id_groups_from_the_last_down)
{
    static Drawn d;
    OutlineScene s(3);
    const Color red(rgb15(31, 0, 0)), blue(rgb15(0, 0, 31));
    s.looks[0].outlineColor = red;
    s.looks[0].polygonId = 3; // its low 3 bits stay
    s.looks[1].outlineColor = blue;
    s.looks[2].polygonId = 1; // plain: as it is, the environment's colour
    d.draw(s.root);
    CHECK(d.polygonsWithId(7 << 3 | 3) > 0 && d.polygonsWithId(6 << 3) > 0 && d.polygonsWithId(1) > 0);
    CHECK(d.polygonsWithId(3) == 0 && d.polygonsWithId(0) == 0);
    CHECK(d.registers.edgeColors[7] == rgb15(31, 0, 0) && d.registers.edgeColors[6] == rgb15(0, 0, 31));
    CHECK(d.registers.edgeColors[0] == 0); // the default environment's edgeColor (black)
    CHECK(d.frame.outlinesLeftOut == 0);

    s.looks[1].outlineColor = red; // the same colour: the same group
    d.draw(s.root);
    CHECK(d.polygonsWithId(7 << 3) > 0 && d.polygonsWithId(6 << 3) == 0);
    CHECK(d.registers.edgeColors[6] == 0); // group 6 back to the environment's
}

TEST(outline_colours_past_eight_or_on_a_plain_group_are_counted)
{
    static Drawn d;
    OutlineScene s(9);
    for (int i = 0; i < 9; i++)
        s.looks[i].outlineColor = Color(rgb15(i + 1, 0, 0));
    d.draw(s.root);
    CHECK(d.frame.outlinesLeftOut == 1); // the ninth
    s.looks[8].outlineColor = Color(0, 0);
    s.looks[8].polygonId = 0;            // plain, in group 0, which the eighth colour took
    d.draw(s.root);
    CHECK(d.frame.outlinesLeftOut == 1);
    s.looks[7].outlineColor = Color(0, 0);
    d.draw(s.root);
    CHECK(d.frame.outlinesLeftOut == 0);
}

TEST(shadow_volume_takes_its_outlined_casters_id)
{
    StandardMaterial3D caster;
    caster.outlineColor = Color(rgb15(0, 31, 0));
    MeshInstance3D parent;
    parent.materialOverride = &caster;
    ShadowVolume3D volume;
    parent.addChild(volume);
    CHECK(volume.material().outlineColor == caster.outlineColor);
    CHECK(volume.material().polygonId == 0); // the renderer gives both group 7: ID 56, not a mask

    static Drawn d;
    OutlineScene s(1);
    s.looks[0].outlineColor = caster.outlineColor;
    ShadowVolume3D shadow;
    s.boxes[0].addChild(shadow);
    s.tree.propagate();
    d.draw(s.root);
    const PolygonList &kept = d.geometry.polygons();
    int shadows = 0, wrong = 0;
    for (int i = 0; i < kept.polygonCount; i++)
    {
        const uint32_t a = kept.polygons[i].attributes;
        if ((a >> 4 & 3) == 3 && polygonId(a) != 0) // a shadow polygon (masks have ID 0)
        {
            shadows++;
            wrong += polygonId(a) != 7 << 3;
        }
    }
    CHECK(shadows > 0 && wrong == 0);
    s.boxes[0].removeChild(shadow);
}
