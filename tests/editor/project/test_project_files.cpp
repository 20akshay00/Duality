// Tests for the FileSystem panel's model (editor/project/game_folder/project_files.h): kinds, asset
// names, the scan's order and what it leaves out.

#include "editor/project/game_folder/project_files.h"
#include "tests/check.h"

#include <filesystem>
#include <fstream>

namespace {

void touch(const std::filesystem::path &p)
{
    std::filesystem::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << "x";
}

const ProjectFileEntry *child(const ProjectFileEntry &e, const std::string &name)
{
    for (const ProjectFileEntry &c : e.children)
        if (c.name == name)
            return &c;
    return nullptr;
}

} // namespace

TEST(project_files_know_kinds_and_asset_names)
{
    CHECK(projectFileKind("art/characters/robot.aseprite") == ProjectFileKind::Art);
    CHECK(projectAssetName("art/characters/robot.aseprite", ProjectFileKind::Art) == "characters/robot");
    CHECK(projectAssetName("art/Logo.PNG", ProjectFileKind::Art) == "Logo");
    CHECK(projectFileKind("scenes/world.scene.json") == ProjectFileKind::Scene);
    CHECK(projectAssetName("scenes/world.scene.json", ProjectFileKind::Scene) == "world");
    CHECK(projectFileKind("sounds/ui/select.sfx.json") == ProjectFileKind::Sound); // a chip sound
    CHECK(projectAssetName("sounds/ui/select.sfx.json", ProjectFileKind::Sound) == "ui/select");
    CHECK(projectAssetName("scenes/old/world.scene.json", ProjectFileKind::Scene).empty()); // not read by the build
    CHECK(projectFileKind("maps/level1.tmj") == ProjectFileKind::Map);
    CHECK(projectAssetName("maps/level1.tmj", ProjectFileKind::Map) == "level1");
    CHECK(projectFileKind("maps/tiles.tsj") == ProjectFileKind::TileSet);
    CHECK(projectFileKind("models/props.glb") == ProjectFileKind::Model);
    CHECK(projectAssetName("models/props.glb", ProjectFileKind::Model) == "props");
    CHECK(projectFileKind("models/trees/Oak.GLTF") == ProjectFileKind::Model);
    CHECK(projectAssetName("models/trees/oak.gltf", ProjectFileKind::Model).empty()); // meshes, no scene
    CHECK(projectFileKind("sounds/fruit/catch.wav") == ProjectFileKind::Sound);
    CHECK(projectAssetName("sounds/fruit/catch.wav", ProjectFileKind::Sound) == "fruit/catch");
    CHECK(projectFileKind("sounds/theme.xm") == ProjectFileKind::Music);
    CHECK(projectFileKind("fonts/ark10.font.json") == ProjectFileKind::Font);
    CHECK(projectAssetName("fonts/ark10.font.json", ProjectFileKind::Font) == "ark10");
    CHECK(projectAssetName("fonts/ark10.bdf", ProjectFileKind::Font).empty());
    CHECK(projectFileKind("source/walker.h") == ProjectFileKind::Script);
    CHECK(projectFileKind("project.json") == ProjectFileKind::Project);
    CHECK(projectFileKind("input.json") == ProjectFileKind::Input);
    CHECK(projectFileKind("notes.md") == ProjectFileKind::Text);
    CHECK(projectFileKind("Makefile") == ProjectFileKind::Other);
    CHECK(projectFileKind("dialogue/intro.ink") == ProjectFileKind::Story);
    CHECK(projectAssetName("dialogue/intro.ink", ProjectFileKind::Story) == "intro");
    CHECK(projectAssetName("dialogue/parts/shop.ink", ProjectFileKind::Story).empty()); // a part, not a story
    // An asset's name only inside its folder.
    CHECK(projectAssetName("docs/shot.png", ProjectFileKind::Art).empty());
}

TEST(project_files_scan_folders_first_and_leave_out_build_output)
{
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "dl_project_files";
    std::filesystem::remove_all(root);
    touch(root / "project.json");
    touch(root / "game.nds");
    touch(root / ".gitignore");
    touch(root / "build" / "registry.json");
    touch(root / "art" / "zebra.png");
    touch(root / "art" / "Apple.png");
    touch(root / "art" / "characters" / "robot.aseprite");
    touch(root / "scenes" / "world.scene.json");

    const ProjectFileEntry tree = scanProjectFiles(root.generic_string());
    CHECK(tree.children.size() == 3); // art, scenes, project.json
    CHECK(tree.children[0].name == "art" && tree.children[1].name == "scenes" && tree.children[2].name == "project.json");
    const ProjectFileEntry *art = child(tree, "art");
    CHECK(art && art->kind == ProjectFileKind::Folder && art->path == "art");
    CHECK(art->children.size() == 3 && art->children[0].name == "characters" && art->children[1].name == "Apple.png" &&
          art->children[2].name == "zebra.png");
    const ProjectFileEntry &robot = art->children[0].children[0];
    CHECK(robot.path == "art/characters/robot.aseprite" && robot.assetName == "characters/robot");
    CHECK(projectFileMatches(tree, "ROB") && projectFileMatches(*art, "robot") && !projectFileMatches(*art, "world"));
    std::filesystem::remove_all(root);
}

TEST(project_files_under_files_are_packed_whatever_their_extension)
{
    CHECK(projectFileKind("files/map.png") == ProjectFileKind::Packed);
    CHECK(projectFileKind("files/old/level.scene.json") == ProjectFileKind::Packed);
    CHECK(projectAssetName("files/map.png", ProjectFileKind::Packed).empty());
    CHECK(projectFileKind("art/files/map.png") == ProjectFileKind::Art);
}
