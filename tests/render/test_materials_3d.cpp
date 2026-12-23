// Lights, materials and the 3D environment (3D-9, docs/learning/3d.html section 5h): the fog table from
// metres, the material converter, what one material sends (renderer_3d::meshLook), the toon
// table, solid-colour textures, and the renderer's lights and registers through the PC's
// geometry engine.

#include "duality/asset_pipeline/models/material_converter.h"
#include "duality/nodes/2d/effects/screen_environment.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/directional_light3d.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/servers/renderer_3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/display_state.h"
#include "duality/platform/three_d/geometry_list.h"
#include "duality/platform/pc/ds_display/geometry_engine.h"
#include "duality/render/3d/fog_table.h"
#include "duality/render/textures/screen_plan_change.h"
#include "duality/render/textures/textures_3d.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cstdlib>
#include <string>
#include <vector>

namespace {

bool within(int a, int b, int tolerance) { return std::abs(a - b) <= tolerance; }

DepthRange perspective(fx12 zNear, fx12 zFar)
{
    DepthRange r;
    r.zNear = zNear;
    r.zFar = zFar;
    return r;
}

} // namespace

// --- Fog table -------------------------------------------------------------------------------

TEST(fog_depth_runs_from_near_to_far)
{
    const DepthRange r = perspective(fx12(1) / 10, 100);
    CHECK(within(fog_table::depthAt(fx12(1) / 10, r), 0, 2));        // z / w = -1 at zNear
    CHECK(within(fog_table::depthAt(100, r), 0x7FFF, 2));           // +1 at zFar
    CHECK(fog_table::depthAt(1, r) > 0x7000);                       // most of z's range is close by
    DepthRange w = r;
    w.wBuffer = true;
    CHECK(fog_table::depthAt(8, w) == (8 * 4096) >> 9);             // w: the distance itself
}

TEST(fog_distance_inverts_depth)
{
    for (bool wBuffer : {false, true})
    {
        DepthRange r = perspective(fx12(1) / 2, 64);
        r.wBuffer = wBuffer;
        for (int metres : {1, 5, 20, 50})
        {
            const fx12 back = fog_table::distanceAt(fog_table::depthAt(metres, r), r);
            CHECK(std::abs(back.raw() - fx12(metres).raw()) < fx12(metres).raw() / 50); // within 2 %
        }
    }
}

TEST(fog_table_is_linear_in_metres)
{
    // From 10 m to 40 m: densities rise from 0 to 127 across the table, evenly in distance.
    const DepthRange r = perspective(1, 100);
    const FogRegisters fog = fog_table::fogFor(10, 40, r);
    CHECK(fog.shift <= 10);
    CHECK(fog.density[0] <= 8);
    CHECK(fog.density[31] == 127);
    for (int i = 1; i < 32; i++)
        CHECK(fog.density[i] >= fog.density[i - 1]);
    // Boundary n's density matches its distance's place between begin and end.
    const int step = 0x400 >> fog.shift;
    for (int i : {4, 12, 20})
    {
        const fx12 d = fog_table::distanceAt(fog.offset + step * (i + 1), r);
        if (d > 10 && d < 40)
            CHECK(within(fog.density[i], int((d.raw() - fx12(10).raw()) * 127LL / fx12(30).raw()), 2));
    }
}

TEST(fog_table_cached_follows_its_inputs)
{
    // Three ranges in turn, then the first again: each answer is fogFor's for the inputs given.
    const DepthRange near = perspective(1, 100), far = perspective(1, 200);
    const auto same = [](const FogRegisters &a, const FogRegisters &b) {
        bool equal = a.offset == b.offset && a.shift == b.shift;
        for (int i = 0; i < 32; i++)
            equal = equal && a.density[i] == b.density[i];
        return equal;
    };
    CHECK(same(fog_table::fogForCached(10, 40, near), fog_table::fogFor(10, 40, near)));
    CHECK(same(fog_table::fogForCached(10, 40, far), fog_table::fogFor(10, 40, far)));
    CHECK(same(fog_table::fogForCached(5, 40, far), fog_table::fogFor(5, 40, far)));
    CHECK(same(fog_table::fogForCached(10, 40, near), fog_table::fogFor(10, 40, near)));
    CHECK(same(fog_table::fogForCached(10, 40, near), fog_table::fogFor(10, 40, near)));
}

// --- Material files --------------------------------------------------------------------------

TEST(material_file_reads_every_key)
{
    ConvertedMaterial m;
    std::vector<std::string> errors;
    const std::string text = R"({ // a comment
        "albedoColor": "#ff000080", "albedoTexture": "checker", "shadingMode": "Toon",
        "specular": "#404040", "emission": "#000010", "cullMode": "Disabled",
        "uv1Scale": [4, 2], "uv1Offset": [0.5, 0], "textureRepeat": false, "fog": false,
        "depthTestEqual": true, "depthDrawTranslucent": true, "wireframe": true, "polygonId": 9,
        "shadowVolume": true })";
    CHECK(parseMaterial("stone.material.json", text, {"checker"}, m, errors));
    CHECK(errors.empty());
    CHECK(m.material.albedoColor.value == rgb15(31, 0, 0) && m.material.albedoColor.alpha == 0x80);
    CHECK(m.albedoTexture == "checker");
    CHECK(m.material.shadingMode == ShadingMode::Toon && m.material.cullMode == CullMode::Disabled);
    CHECK(m.material.uv1Scale == (Vector2{4, 2}) && m.material.uv1Offset == (Vector2{fx12(1) / 2, 0}));
    CHECK(!m.material.textureRepeat && !m.material.fog && m.material.depthTestEqual);
    CHECK(m.material.depthDrawTranslucent && m.material.wireframe && m.material.polygonId == 9);
    CHECK(m.material.shadowVolume);
    m.name = "shadow";
    CHECK(materialsToCpp({m}).find(", 9, nullptr, true};") != std::string::npos); // after albedoViewport
}

TEST(material_file_reads_an_outline_colour)
{
    ConvertedMaterial m;
    std::vector<std::string> errors;
    CHECK(parseMaterial("ink.material.json", R"({ "outlineColor": "#0000ff" })", {}, m, errors));
    CHECK(m.material.outlineColor.value == rgb15(0, 0, 31) && m.material.outlineColor.alpha == 255);
    m.name = "ink";
    CHECK(materialsToCpp({m}).find(", 0, nullptr, false, ") != std::string::npos); // shadowVolume written before it
    CHECK(!parseMaterial("bad.material.json", R"({ "outlineColor": 3 })", {}, m, errors));
}

TEST(material_file_reports_mistakes)
{
    ConvertedMaterial m;
    std::vector<std::string> errors;
    CHECK(!parseMaterial("bad.material.json",
                         R"({ "shadingMode": "Phong", "polygonId": 64, "albedoTexture": "nope", "glow": 1 })",
                         {"checker"}, m, errors));
    CHECK(errors.size() == 4);
    CHECK(errors[0].find("bad.material.json: error:") == 0);
}

TEST(material_names_and_generated_cpp)
{
    CHECK(materialName("materials", "materials/walls/stone.material.json") == "walls/stone");
    ConvertedMaterial m;
    m.name = "walls/stone";
    m.albedoTexture = "checker";
    const std::string cpp = materialsToCpp({m});
    CHECK(cpp.find("MaterialEntry material_walls_stone_entry(\"walls/stone\"") != std::string::npos);
    CHECK(cpp.find("\"Tv\"") == std::string::npos);
}

TEST(a_material_may_show_a_sub_viewports_picture)
{
    ConvertedMaterial m;
    std::vector<std::string> errors;
    CHECK(parseMaterial("screen.material.json", R"({ "albedoViewport": "Tv", "shadingMode": "Unshaded" })", {}, m,
                        errors));
    CHECK(m.albedoViewport == "Tv" && !m.material.albedoViewport); // named in the generated code
    m.name = "screen";
    CHECK(materialsToCpp({m}).find(", 0, \"Tv\"};") != std::string::npos); // after polygonId
    CHECK(!parseMaterial("bad.material.json", R"({ "albedoViewport": 3 })", {}, m, errors));
    RuntimeMaterials materials; // the editor's and the PC host's: the name kept alive with the material
    m.albedoViewport = "Tv";
    materials.add(m);
    const StandardMaterial3D *found = StandardMaterial3D::find("screen");
    CHECK(found && found->albedoViewport && std::string(found->albedoViewport) == "Tv");
}

TEST(runtime_materials_are_found_by_name_while_they_live)
{
    {
        RuntimeMaterials materials;
        ConvertedMaterial m;
        m.name = "glass";
        m.material.albedoColor = Color(rgb15(0, 31, 31), 128);
        materials.add(m);
        StandardMaterial3D *found = StandardMaterial3D::find("glass");
        CHECK(found && found->albedoColor.alpha == 128);
        CHECK(std::string(StandardMaterial3D::nameOf(found)) == "glass");
    }
    CHECK(!StandardMaterial3D::find("glass"));
}

// --- What a material sends -------------------------------------------------------------------

TEST(material_lambert_folds_ambient_into_emission)
{
    StandardMaterial3D m;
    m.albedoColor = Color(rgb15(31, 16, 0));
    const renderer_3d::MeshLook look =
        renderer_3d::meshLook(m, 0b0101, renderer_3d::ShadeTable::None, rgb15(8, 8, 8), {}, {});
    CHECK(look.drawn && !look.textured);
    CHECK(look.attributes.lights == 0b0101 && look.attributes.mode == GxPolygonMode::Modulation);
    CHECK(look.diffuse == rgb15(31, 16, 0) && look.ambient == 0);
    CHECK(look.emission == rgb15(8, 4, 0)); // albedo x ambient
    CHECK(look.attributes.front && !look.attributes.back && look.attributes.alpha == 31);
}

TEST(material_unshaded_sets_the_vertex_colour)
{
    StandardMaterial3D m;
    m.shadingMode = ShadingMode::Unshaded;
    m.albedoColor = Color(rgb15(3, 4, 5));
    const renderer_3d::MeshLook look = renderer_3d::meshLook(m, 0b1111, renderer_3d::ShadeTable::None, 0, {}, {});
    CHECK(look.attributes.lights == 0);
    CHECK(look.diffuseAsColor && look.diffuse == rgb15(3, 4, 5) && look.emission == rgb15(3, 4, 5));
}

TEST(material_switches_reach_polygon_attributes)
{
    StandardMaterial3D m;
    m.albedoColor = Color(0x7FFF, 128);
    m.cullMode = CullMode::Disabled;
    m.polygonId = 17;
    m.fog = false;
    m.depthTestEqual = true;
    const renderer_3d::MeshLook look = renderer_3d::meshLook(m, 1, renderer_3d::ShadeTable::None, 0, {}, {});
    CHECK(look.attributes.alpha == 16 && look.attributes.front && look.attributes.back);
    CHECK(look.attributes.id == 17 && !look.attributes.fog && look.attributes.depthEqual);
    m.albedoColor.alpha = 0;
    CHECK(!renderer_3d::meshLook(m, 1, renderer_3d::ShadeTable::None, 0, {}, {}).drawn);
    m.wireframe = true;
    const renderer_3d::MeshLook wire = renderer_3d::meshLook(m, 1, renderer_3d::ShadeTable::None, 0, {}, {});
    CHECK(wire.drawn && wire.attributes.alpha == 0);
}

TEST(material_toon_lit_white_with_a_solid_texture)
{
    StandardMaterial3D m;
    m.shadingMode = ShadingMode::Toon;
    m.albedoColor = Color(rgb15(0, 0, 31));
    renderer_3d::AlbedoTexture solid;
    solid.ready = true;
    solid.imageParameter = 0x12345;
    solid.paletteParameter = 7;
    const renderer_3d::MeshLook toon = renderer_3d::meshLook(m, 1, renderer_3d::ShadeTable::Toon, 0, {}, solid);
    CHECK(toon.attributes.mode == GxPolygonMode::ToonHighlight && toon.diffuse == rgb15(31, 31, 31));
    CHECK(toon.textured && toon.imageParameter == 0x12345 && toon.paletteParameter == 7);
    // Without the table (another mode has it): plain Lambert in its own colour.
    const renderer_3d::MeshLook plain =
        renderer_3d::meshLook(m, 1, renderer_3d::ShadeTable::Highlight, 0, {}, solid);
    CHECK(plain.attributes.mode == GxPolygonMode::Modulation && plain.diffuse == rgb15(0, 0, 31) && !plain.textured);
}

TEST(material_texture_matrix_scales_unit_coordinates_to_texels)
{
    StandardMaterial3D m;
    m.uv1Scale = {4, 2};
    renderer_3d::AlbedoTexture t;
    t.ready = true;
    t.width = 32;
    t.height = 16;
    t.imageParameter = gxTextureImage(GxTextureImage{0x800, 32, 16, 3, false, false, false, false, true});
    const renderer_3d::MeshLook look = renderer_3d::meshLook(m, 1, renderer_3d::ShadeTable::None, 0, t, {});
    CHECK(look.textured);
    CHECK(((look.imageParameter >> 16) & 3) == 3);                  // repeat on (textureRepeat)
    CHECK((look.imageParameter >> 30) == uint32_t(GxTexCoordSource::TexCoord));
    CHECK((look.imageParameter & 0x3FFFFFFF & ~(0xFu << 16)) == (t.imageParameter & ~(0xFu << 16))); // the rest kept
    // u = 1 (4096) -> 32 texels x 4 repeats, in sixteenths: (4096 m0) >> 12.
    CHECK(((int64_t(4096) * look.textureMatrix.words[0]) >> 12) == 32 * 4 * 16);
    CHECK(((int64_t(4096) * look.textureMatrix.words[5]) >> 12) == 16 * 2 * 16);
}

TEST(toon_bands_and_highlight_ramp)
{
    uint16_t table[32];
    renderer_3d::toonBands(rgb15(1, 2, 3), rgb15(30, 30, 30), fx12(1) / 2, table);
    CHECK(table[0] == rgb15(1, 2, 3) && table[15] == rgb15(1, 2, 3));
    CHECK(table[16] == rgb15(30, 30, 30) && table[31] == rgb15(30, 30, 30));
    renderer_3d::highlightRamp(rgb15(31, 31, 31), fx12(3) / 4, table);
    CHECK(table[0] == 0 && table[23] == 0);
    CHECK(table[31] == rgb15(31, 31, 31));
    CHECK((table[27] & 31) > 0 && (table[27] & 31) < 31);
}

// --- Solid colours ---------------------------------------------------------------------------

TEST(solid_colours_share_texels_and_keep_one_palette_each)
{
    host_platform::reset();
    ScreenPlan plan;
    plan.roles[0] = LayerRole::ThreeD;
    plan.roles[2] = plan.roles[3] = LayerRole::Off;
    screen_plan::change(VramRecipe::threeD(), plan, ScreenPlan::standard());
    uint32_t imageA, paletteA, imageB, paletteB, imageC, paletteC;
    CHECK(textures_3d::solidColour(rgb15(31, 0, 0), imageA, paletteA));
    CHECK(textures_3d::solidColour(rgb15(0, 31, 0), imageB, paletteB));
    CHECK(textures_3d::solidColour(rgb15(31, 0, 0), imageC, paletteC));
    CHECK(imageA == imageB && paletteA != paletteB && paletteC == paletteA);
    screen_plan::change(VramRecipe::twoD(), ScreenPlan::standard(), ScreenPlan::standard());
    CHECK(!textures_3d::solidColour(rgb15(31, 0, 0), imageA, paletteA)); // no 3D memory
}

// --- The renderer ----------------------------------------------------------------------------

namespace {
struct Drawn3D
{
    uint32_t words[8192];
    GeometryCall calls[64];
    GeometryList list{words, 8192, calls, 64};
    GeometryEngine engine;
    ThreeDState registers;
    renderer_3d::Frame3D frame;

    const PolygonList &draw(Node &root)
    {
        list.clear();
        frame = renderer_3d::build(root, list, registers);
        list.finish(GxSwap{});
        engine.run(list);
        return engine.polygons();
    }
};
} // namespace

TEST(renderer_3d_lights_follow_the_world_not_the_camera)
{
    // A light shining straight down lights a floor plane fully, wherever the camera looks from.
    for (Vector3 from : {Vector3{0, 3, 3}, Vector3{3, 3, 0}, Vector3{-2, 3, -2}})
    {
        Node root;
        Camera3D camera;
        DirectionalLight3D sun;
        MeshInstance3D floor;
        sun.rotation.x = -8192; // forward (-z) turned to point down
        floor.mesh = Mesh::find("PlaneMesh");
        camera.position = from;
        root.addChild(camera);
        root.addChild(sun);
        root.addChild(floor);
        SceneTree tree;
        tree.setRoot(root);
        tree.propagate();
        camera.lookAt({0, 0, 0});
        tree.propagate();
        static Drawn3D d;
        const PolygonList &kept = d.draw(root);
        CHECK(kept.polygonCount == 1);
        const GxScreenVertex &v = kept.vertices[kept.polygons[0].vertices[0]];
        CHECK(v.r >= 61); // full diffuse (31) + ambient, saturated
    }
}

TEST(renderer_3d_cull_mask_picks_the_lights)
{
    Node root;
    Camera3D camera;
    DirectionalLight3D a, b;
    MeshInstance3D box;
    a.lightCullMask = 1;
    b.lightCullMask = 2;
    box.mesh = Mesh::find("BoxMesh");
    box.position = {0, 0, -3};
    box.layers = 2;
    root.addChild(camera);
    root.addChild(a);
    root.addChild(b);
    root.addChild(box);
    SceneTree tree;
    tree.setRoot(root);
    tree.propagate();
    static Drawn3D d;
    const PolygonList &kept = d.draw(root);
    CHECK(kept.polygonCount == 1);
    CHECK((kept.polygons[0].attributes & 0xF) == 0b10); // only light slot 1 (b)
}

TEST(renderer_3d_environment_sets_fog_and_toon)
{
    host_platform::reset();
    Node root;
    Camera3D camera;
    ScreenEnvironment env;
    MeshInstance3D box;
    StandardMaterial3D toon;
    toon.shadingMode = ShadingMode::Toon;
    env.fogEnabled = true;
    env.fogDepthBegin = 5;
    env.fogDepthEnd = 50;
    env.edgeMarking = true;
    env.edgeColor = Color(rgb15(1, 2, 3));
    env.alphaScissorThreshold = fx12(1) / 2;
    env.wBuffer = true;
    box.mesh = Mesh::find("BoxMesh");
    box.position = {0, 0, -3};
    box.materialOverride = &toon;
    root.addChild(camera);
    root.addChild(env);
    root.addChild(box);
    SceneTree tree;
    tree.setRoot(root);
    tree.propagate();
    static Drawn3D d;
    d.draw(root);
    const ThreeDState &s = d.registers;
    CHECK(s.control & gx_control::FOG);
    CHECK(s.control & gx_control::EDGE_MARKING);
    CHECK(s.control & gx_control::ALPHA_TEST);
    CHECK(!(s.control & gx_control::HIGHLIGHT));
    CHECK(s.edgeColors[7] == rgb15(1, 2, 3));
    CHECK(s.alphaTestReference == 15);
    CHECK(s.fogTable[31] == 127);
    CHECK(d.frame.table == renderer_3d::ShadeTable::Toon && d.frame.wBuffer);
    CHECK(s.toonTable[0] == env.toonShadowColor.value && s.toonTable[31] == env.toonLightColor.value);
}
