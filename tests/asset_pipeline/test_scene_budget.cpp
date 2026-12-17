// Tests for a scene's build-time budget (G2, asset_pipeline/scenes/scene_budget.h): polygons and vertices
// added up through instances, textures placed in 3D texture memory by the scene's VRAM recipe.

#include "duality/asset_pipeline/scenes/scene_budget.h"
#include "tests/check.h"

#include <string>

namespace {

bool mentions(const std::vector<std::string> &messages, const std::string &part)
{
    for (const std::string &m : messages)
        if (m.find(part) != std::string::npos)
            return true;
    return false;
}

BudgetedNode kindOf(const std::string &type)
{
    return type == "MeshInstance3D" ? BudgetedNode::Mesh
         : type == "Particles3D"    ? BudgetedNode::Particles
         : type == "Sprite2D"       ? BudgetedNode::Sprite
         : type == "Sprite3D"       ? BudgetedNode::Sprite3D
         : type == "RearPlane3D"    ? BudgetedNode::RearPlane
                                    : BudgetedNode::Other;
}

// A sky (512 x 256, 256 colours: 128 KB, a whole slot), a tuft (64 x 64, 16 colours: 2 KB), a ruin in
// Compressed4x4 (256 x 256: 16 KB of texels and 8 KB of block indices), sparks for particles.
SceneBudgetBook book()
{
    SceneBudgetBook b;
    b.textures["sky"] = {TexelFormat::Palette256, 512, 256, 1, 256};
    b.textures["tuft"] = {TexelFormat::Palette16, 64, 64, 1, 16};
    b.textures["ruin"] = {TexelFormat::Compressed4x4, 256, 256, 1, 64};
    b.textures["sparks"] = {TexelFormat::A3I5, 32, 32, 4, 32};
    b.meshes["m/Sky"] = {128, 288, {"m/SkyMat"}};
    b.meshes["m/Tuft"] = {72, 288, {"m/TuftMat"}};
    b.meshes["m/Ruin"] = {1000, 2800, {"m/RuinMat", "m/RuinMat"}};
    b.materialTextures = {{"m/SkyMat", "sky"}, {"m/TuftMat", "tuft"}, {"m/RuinMat", "ruin"}};
    b.effects["fire"] = {60, "sparks"};
    return b;
}

std::string mesh(const std::string &name, const std::string &meshName)
{
    return R"({ "name": ")" + name + R"(", "type": "MeshInstance3D", "parent": ".", "props": { "mesh": ")" + meshName +
           R"(" } })";
}

std::string scene(const std::string &recipe, const std::string &nodes)
{
    return R"({ "vramRecipe": ")" + recipe + R"(", "nodes": [ { "name": "Root", "type": "Node3D" }, )" + nodes + "] }";
}

} // namespace

TEST(scene_budget_fails_textures_past_the_recipes_memory)
{
    // "3D" maps slot 0 only: the sky fills it, and the tuft has no room (the look test's first panic).
    const SceneBudget full = sceneBudget(scene("3D", mesh("Sky", "m/Sky") + ", " + mesh("Tuft", "m/Tuft")), {}, book(),
                                         VramRecipe::twoD(), kindOf);
    CHECK(full.errors.size() == 1);
    CHECK(mentions(full.errors, "3D texture memory full: texture 'tuft' (64x64 Palette16, 2 KB) doesn't fit"));
    CHECK(mentions(full.errors, "maps slots 0") && mentions(full.errors, "sky: 128 KB in slot 0"));

    // Compressed4x4 needs slot 1 as well.
    const SceneBudget compressed = sceneBudget(scene("3D", mesh("Ruin", "m/Ruin")), {}, book(), VramRecipe::twoD(), kindOf);
    CHECK(mentions(compressed.errors, "Compressed4x4 needs slot 1"));

    // "3DBigTextures" maps slots 0 and 1: the sky takes slot 0, where the ruin's texels must go.
    const std::string three = mesh("Sky", "m/Sky") + ", " + mesh("Ruin", "m/Ruin") + ", " + mesh("Tuft", "m/Tuft");
    const SceneBudget big = sceneBudget(scene("3DBigTextures", three), {}, book(), VramRecipe::twoD(), kindOf);
    CHECK(mentions(big.errors, "texture 'ruin' (256x256 Compressed4x4, 16 KB) doesn't fit"));
    CHECK(mentions(big.errors, "maps slots 0, 1."));

    // "3DAllVram" maps all four: the sky goes to slot 3, the ruin's texels to 0 and its indices to 1.
    const SceneBudget all = sceneBudget(scene("3DAllVram", three), {}, book(), VramRecipe::twoD(), kindOf);
    CHECK(all.errors.empty());
    CHECK(all.placed.size() == 3); // the ruin's two surfaces share one texture
    CHECK(all.slotBytes[3] == 128 * 1024 && all.slotBytes[1] == 8 * 1024);
    CHECK(all.slotBytes[0] + all.slotBytes[2] == 16 * 1024 + 2048);
    CHECK(all.paletteBytes > 0);

    // No 3D texture memory at all: the 2D recipe.
    const SceneBudget twoD = sceneBudget(scene("2D", mesh("Tuft", "m/Tuft")), {}, book(), VramRecipe::twoD(), kindOf);
    CHECK(mentions(twoD.errors, "gives 3D no texture memory"));
}

TEST(scene_budget_adds_polygons_through_instances_and_warns_near_the_limit)
{
    // A level instancing a ruin scene twice, a fire, and sprites: two quads on the top screen, none on the
    // bottom. 2 x 1000 + 60 + 1 polygons: past 90 % of 2048.
    const std::string ruinScene = R"({ "nodes": [ { "name": "Ruin", "type": "Node3D" }, )" + mesh("Mesh", "m/Ruin") + "] }";
    const SceneSource sources = [&](const std::string &name) -> std::optional<std::string> {
        if (name == "ruin")
            return ruinScene;
        return std::nullopt;
    };
    const std::string level = scene(
        "3DBigTextures",
        R"({ "name": "A", "parent": ".", "instance": "ruin" }, { "name": "B", "parent": ".", "instance": "ruin" },
           { "name": "Fire", "type": "Particles3D", "parent": ".", "props": { "effect": "fire" } },
           { "name": "Up", "type": "Sprite2D", "parent": ".", "props": { "texture": "tuft" } },
           { "name": "Down", "type": "Sprite2D", "parent": ".", "props": { "texture": "sky", "screens": "Bottom" } })");
    const SceneBudget b = sceneBudget(level, sources, book(), VramRecipe::twoD(), kindOf);
    CHECK(b.errors.empty());
    CHECK(b.polygons == 2061 && b.vertices == 2 * 2800 + 240 + 4);
    CHECK(b.placed.size() == 3); // ruin, sparks, tuft: once each, in tree order
    CHECK(b.placed[0].name == "ruin" && b.placed[1].name == "sparks" && b.placed[2].name == "tuft");
    CHECK(mentions(b.warnings, "up to 2061 polygons and 5844 vertices a frame"));
    const std::string line = sceneBudgetLine("scenes/level.scene.json", b);
    CHECK(line.find("scenes/level.scene.json: at most 2061 polygons (100 %) and 5844 vertices (95 %)") == 0);
    CHECK(line.find("slot 1 ") != std::string::npos && line.find("palettes ") != std::string::npos);

    // One ruin: under the warning, and a scene with nothing 3D in it isn't a 3D scene.
    const SceneBudget one = sceneBudget(scene("3DBigTextures", mesh("Mesh", "m/Ruin")), {}, book(), VramRecipe::twoD(), kindOf);
    CHECK(one.warnings.empty() && one.threeD());
    CHECK(!sceneBudget(scene("2D", R"({ "name": "Label", "type": "Label", "parent": "." })"), {}, book(),
                       VramRecipe::twoD(), kindOf)
               .threeD());
}

TEST(scene_budget_counts_sprite3d_on_any_screen)
{
    // On the bottom screen's own scene a Sprite2D takes no 3D memory; a Sprite3D always holds its quad form.
    const std::string bottom =
        R"({ "layout": "Single", "screen": "Bottom", "vramRecipe": "3DBigTextures", "nodes": [ { "name": "Root", "type": "Node3D" },
             { "name": "Flat", "type": "Sprite2D", "parent": ".", "props": { "texture": "sky" } },
             { "name": "Standing", "type": "Sprite3D", "parent": ".", "props": { "texture": "tuft" } } ] })";
    const SceneBudget b = sceneBudget(bottom, {}, book(), VramRecipe::twoD(), kindOf);
    CHECK(b.polygons == 1 && b.vertices == 4);
    CHECK(b.placed.size() == 1 && b.placed[0].name == "tuft");
}

TEST(scene_budget_leaves_sprites_out_under_a_recipe_without_3d_textures)
{
    // The "2D" recipe gives 3D no texture memory, so a Sprite2D on the main engine's screen is drawn through OAM
    // (Texture::uploadQuad): no quad, no 3D texture, and no error. A Sprite3D there still needs one.
    const std::string flat = R"({ "name": "Flat", "type": "Sprite2D", "parent": ".", "props": { "texture": "tuft" } })";
    const SceneBudget twoD = sceneBudget(scene("2D", flat), {}, book(), VramRecipe::twoD(), kindOf);
    CHECK(twoD.errors.empty());
    CHECK(twoD.polygons == 0 && twoD.vertices == 0 && twoD.placed.empty());
    // Under a recipe with 3D texture memory the same sprite holds its quad form.
    const SceneBudget threeD = sceneBudget(scene("3DBigTextures", flat), {}, book(), VramRecipe::twoD(), kindOf);
    CHECK(threeD.polygons == 1 && threeD.placed.size() == 1);
    const std::string standing = R"({ "name": "Standing", "type": "Sprite3D", "parent": ".", "props": { "texture": "tuft" } })";
    CHECK(!sceneBudget(scene("2D", standing), {}, book(), VramRecipe::twoD(), kindOf).errors.empty());
}

TEST(scene_budget_warns_near_the_group_membership_limit)
{
    // Each node in two groups; an instance's own groups count too. DL_GROUP_MEMBERSHIPS is 128 in the tests.
    const auto members = [](int nodes) {
        std::string list;
        for (int i = 0; i < nodes; i++)
            list += (i ? ", " : "") + std::string(R"({ "name": "N)") + std::to_string(i) +
                    R"(", "type": "Node", "parent": ".", "groups": ["enemies", "burnable"] })";
        return list;
    };
    const std::string inner = R"({ "nodes": [ { "name": "Root", "type": "Node", "groups": ["props"] } ] })";
    const SceneSource sources = [&](const std::string &name) -> std::optional<std::string> {
        return name == "crate" ? std::optional<std::string>(inner) : std::nullopt;
    };
    const std::string crate = R"({ "name": "Crate", "parent": ".", "instance": "crate", "groups": ["loot"] })";

    const SceneBudget under = sceneBudget(scene("2D", members(57)), sources, book(), VramRecipe::twoD(), kindOf);
    CHECK(under.groupMemberships == 114 && under.warnings.empty()); // 89 %

    const SceneBudget near = sceneBudget(scene("2D", members(57) + ", " + crate), sources, book(), VramRecipe::twoD(), kindOf);
    CHECK(near.groupMemberships == 116); // 90.6 %
    CHECK(mentions(near.warnings, "116 group memberships"));
    CHECK(mentions(near.warnings, "Group memberships"));
    CHECK(!near.threeD()); // warned about, though nothing in it is 3D
}
