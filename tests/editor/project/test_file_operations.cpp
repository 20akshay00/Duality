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
