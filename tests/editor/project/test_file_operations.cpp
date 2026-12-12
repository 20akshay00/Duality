// Tests for the FileSystem panel's operations (editor/project/game_folder/file_operations.h): names,
// rename and move on disk, and the scene references that follow.

#include "editor/project/game_folder/file_operations.h"
#include "tests/check.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

void write(const fs::path &p, const std::string &text)
{
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

std::string read(const fs::path &p)
{
    std::ifstream in(p, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

const AssetProperties PROPERTIES{{"Texture", {"texture"}}, {"Sound", {"stream"}}, {"Scene", {"scene"}}, {"TileMap", {"map"}}};

} // namespace

TEST(file_operations_check_names)
{
    CHECK(fileNameProblem("robot.png").empty());
    CHECK(!fileNameProblem("").empty() && !fileNameProblem("a/b").empty() && !fileNameProblem("x.").empty());
}

TEST(file_operations_rename_and_move_on_disk)
{
    const fs::path root = fs::temp_directory_path() / "dl_file_operations";
    fs::remove_all(root);
    write(root / "art/robot.png", "r");
    std::string error;
    CHECK(makeProjectFolder(root.generic_string(), "art", "characters", error) == "art/characters");
    CHECK(moveProjectEntry(root.generic_string(), "art/robot.png", "art/characters", error) == "art/characters/robot.png");
    CHECK(renameProjectEntry(root.generic_string(), "art/characters/robot.png", "hero.png", error) == "art/characters/hero.png");
    CHECK(read(root / "art/characters/hero.png") == "r");
    CHECK(moveProjectEntry(root.generic_string(), "art", "art/characters", error).empty() && !error.empty());
    write(root / "art/other.png", "o");
    CHECK(renameProjectEntry(root.generic_string(), "art/other.png", "characters", error).empty()); // taken
}

TEST(file_operations_work_out_asset_renames)
{
    const fs::path root = fs::temp_directory_path() / "dl_file_renames";
    fs::remove_all(root);
    write(root / "art/heroes/robot.png", "r");
    write(root / "art/heroes/bat.aseprite", "b");
    // The folder art/enemies was renamed art/heroes: both its textures change name.
    std::vector<AssetRename> r = assetRenames(root.generic_string(), "art/enemies", "art/heroes");
    CHECK(r.size() == 2);
    CHECK(std::any_of(r.begin(), r.end(), [](const AssetRename &a) { return a.from == "enemies/robot" && a.to == "heroes/robot"; }));
    r = assetRenames(root.generic_string(), "art/heroes/robot2.png", "art/heroes/robot.png");
    CHECK(r.size() == 1 && r[0].kind == ProjectFileKind::Art && r[0].from == "heroes/robot2");
}

TEST(file_operations_update_scene_references)
{
    const std::string scene = R"json({ "nodes": [
        { "name": "World", "type": "Node2D" },
        { "name": "Robot", "type": "Sprite2D", "parent": ".", "props": { "texture": "robot", "name2": "robot" } },
        { "name": "Coin1", "instance": "coin", "parent": ".", "overrides": { "Sprite": { "texture": "robot" } } },
        { "name": "Ground", "type": "TileMapLayer", "parent": ".", "props": { "map": "level1/Front" } } ] })json";
    const std::vector<AssetRename> renames{{ProjectFileKind::Art, "robot", "hero"},
                                           {ProjectFileKind::Scene, "coin", "gem"},
                                           {ProjectFileKind::Map, "level1", "cave"}};
    const std::optional<std::string> out = renameInScene(scene, renames, PROPERTIES);
    CHECK(out.has_value());
    CHECK(out && out->find("\"texture\": \"hero\"") != std::string::npos);
    CHECK(out && out->find("\"name2\": \"robot\"") != std::string::npos); // not a Texture property
    CHECK(out && out->find("\"instance\": \"gem\"") != std::string::npos);
    CHECK(out && out->find("\"map\": \"cave/Front\"") != std::string::npos);
    CHECK(out && out->find("\"texture\": \"robot\"") == std::string::npos); // the override too
    CHECK(!renameInScene(scene, {{ProjectFileKind::Sound, "jump", "hop"}}, PROPERTIES));
}

TEST(file_operations_rename_a_model_and_its_names)
{
    const std::string scene = R"json({ "nodes": [
        { "name": "World", "type": "Node3D" },
        { "name": "Dome", "instance": "sky", "parent": "." },
        { "name": "Rock", "type": "MeshInstance3D", "parent": ".",
          "props": { "mesh": "sky/Dome", "materialOverride": "sky/Sky", "other": "sky/Dome" } },
        { "name": "Box", "type": "MeshInstance3D", "parent": ".", "props": { "mesh": "skyline/Box", "materialOverride": "clay" } } ] })json";
    const AssetProperties properties{{"Scene", {"scene"}}, {"Mesh", {"mesh"}}, {"Material", {"materialOverride"}}};
    const std::optional<std::string> out =
        renameInScene(scene, {{ProjectFileKind::Model, "sky", "heavens"}, {ProjectFileKind::Material, "clay", "stone"}}, properties);
    CHECK(out && out->find("\"instance\": \"heavens\"") != std::string::npos);
    CHECK(out && out->find("\"mesh\": \"heavens/Dome\"") != std::string::npos);
    CHECK(out && out->find("\"materialOverride\": \"heavens/Sky\"") != std::string::npos);
    CHECK(out && out->find("\"other\": \"sky/Dome\"") != std::string::npos);   // not a Mesh property
    CHECK(out && out->find("\"mesh\": \"skyline/Box\"") != std::string::npos); // only "sky/..." is the model's
    CHECK(out && out->find("\"materialOverride\": \"stone\"") != std::string::npos);
}

TEST(file_operations_update_materials_and_settings)
{
    // Only the value changes: the comment and the layout stay.
    const std::string material = "{\n  // the dome\n  \"albedoTexture\": \"sky/sky_panorama\", \"fog\": false\n}\n";
    std::optional<std::string> out = renameInMaterial(material, {{ProjectFileKind::Model, "sky", "heavens"}});
    CHECK(out && *out == "{\n  // the dome\n  \"albedoTexture\": \"heavens/sky_panorama\", \"fog\": false\n}\n");
    out = renameInMaterial("{ \"albedoTexture\": \"checker\" }", {{ProjectFileKind::Art, "checker", "tiles"}});
    CHECK(out && *out == "{ \"albedoTexture\": \"tiles\" }");
    CHECK(!renameInMaterial(material, {{ProjectFileKind::Art, "sky", "heavens"}})); // a texture's whole name only
    out = renameInEffect("{ \"texture\": \"glow\", \"layers\": [] }", {{ProjectFileKind::Art, "glow", "spark"}});
    CHECK(out && *out == "{ \"texture\": \"spark\", \"layers\": [] }");

    const std::string settings = "{\n  \"name\": \"play\",\n  \"startScene\": \"play\", // first\n  \"startSceneOther\": \"map\"\n}\n";
    out = renameInProjectSettings(settings, {{ProjectFileKind::Scene, "play", "level1"}, {ProjectFileKind::Map, "map", "cave"}});
    CHECK(out && *out == "{\n  \"name\": \"play\",\n  \"startScene\": \"level1\", // first\n  \"startSceneOther\": \"cave\"\n}\n");
    CHECK(!renameInProjectSettings(settings, {{ProjectFileKind::Art, "play", "x"}}));
}

TEST(file_operations_refuse_moves_that_lose_names)
{
    const fs::path root = fs::temp_directory_path() / "dl_file_losing";
    fs::remove_all(root);
    write(root / "art/robot.png", "r");
    write(root / "art/notes.txt", "n");
    write(root / "scenes/level1.scene.json", "{}");
    const std::string folder = root.generic_string();
    CHECK(assetsLosingNames(folder, "art/robot.png", "art/heroes/robot.png").empty());
    CHECK(assetsLosingNames(folder, "art/robot.png", "sounds/robot.png").size() == 1);
    CHECK(assetsLosingNames(folder, "art/robot.png", "art/robot.txt").size() == 1); // no longer art
    CHECK(assetsLosingNames(folder, "art/notes.txt", "notes.txt").empty());         // never an asset
    CHECK(assetsLosingNames(folder, "scenes/level1.scene.json", "scenes/old/level1.scene.json").size() == 1);
    CHECK(assetsLosingNames(folder, "art", "old/art").size() == 1); // a folder: the assets inside
}

TEST(file_operations_move_companions)
{
    const fs::path root = fs::temp_directory_path() / "dl_file_companions";
    fs::remove_all(root);
    write(root / "art/heroes/robot.png", "r");
    write(root / "art/robot.import.json", "{}");
    write(root / "models/heavens.glb", "m");
    write(root / "models/sky.import.json", "{}");
    write(root / "materials/sky/Sky.material.json", "{}");
    const std::string folder = root.generic_string();
    std::vector<std::string> notes;
    auto moved = moveCompanions(folder, "art/robot.png", "art/heroes/robot.png", notes);
    CHECK(moved.size() == 1 && fs::exists(root / "art/heroes/robot.import.json"));
    moved = moveCompanions(folder, "models/sky.glb", "models/heavens.glb", notes);
    CHECK(moved.size() == 2 && fs::exists(root / "models/heavens.import.json") &&
          fs::exists(root / "materials/heavens/Sky.material.json") && !fs::exists(root / "materials/sky"));
    CHECK(notes.empty());
    const std::vector<AssetRename> r = assetRenames(folder, "materials/sky/Sky.material.json", "materials/heavens/Sky.material.json");
    CHECK(r.size() == 1 && r[0].kind == ProjectFileKind::Material && r[0].from == "sky/Sky" && r[0].to == "heavens/Sky");
}

TEST(file_operations_skip_open_scenes)
{
    const fs::path root = fs::temp_directory_path() / "dl_file_skip";
    fs::remove_all(root);
    const std::string scene = R"json({ "nodes": [ { "name": "Coin", "instance": "coin" } ] })json";
    write(root / "scenes/a.scene.json", scene);
    write(root / "scenes/b.scene.json", scene);
    const std::vector<std::string> changed = renameInScenes(root.generic_string(), {{ProjectFileKind::Scene, "coin", "gem"}},
                                                            PROPERTIES, {"scenes/b.scene.json"});
    CHECK(changed == std::vector<std::string>{"a"});
    CHECK(read(root / "scenes/b.scene.json") == scene);
}
