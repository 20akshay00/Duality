// Tests for importing files dropped from the file manager (editor/project/game_folder/file_import.h):
// names, where each kind goes, clashes, what a map brings along, refusals.

#include "editor/project/game_folder/file_import.h"
#include "tests/check.h"

#include <filesystem>
#include <fstream>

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
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

bool mentions(const std::vector<std::string> &lines, const std::string &text)
{
    for (const std::string &l : lines)
        if (l.find(text) != std::string::npos)
            return true;
    return false;
}

// A fresh outside folder and project folder.
struct ImportFolders
{
    fs::path outside, project;
    explicit ImportFolders(const char *name)
    {
        const fs::path base = fs::temp_directory_path() / name;
        fs::remove_all(base);
        outside = base / "outside";
        project = base / "project";
        fs::create_directories(outside);
        fs::create_directories(project);
    }
    std::string out(const std::string &rel) const { return (outside / rel).generic_string(); }
};

} // namespace

TEST(imported_names_are_safe_for_the_build)
{
    CHECK(importFileName("Robot Walk-2.PNG") == "robot_walk_2.png");
    CHECK(importFileName("Boss  (final).aseprite") == "boss_final.aseprite");
    CHECK(importFileName("Level One.scene.json") == "level_one.scene.json");
    CHECK(importFileName("1-1.tmj") == "_1_1.tmj");  // a map names an identifier
    CHECK(importFileName("01.png") == "01.png");     // a texture name needn't
    CHECK(importFileName("Ark 10.font.json") == "ark_10.font.json");
    CHECK(importFileName("(!).png") == "");
}

TEST(imported_files_go_where_the_build_reads_them)
{
    CHECK(importFolder(ProjectFileKind::Art, "") == "art");
    CHECK(importFolder(ProjectFileKind::Art, "art/characters") == "art/characters");
    CHECK(importFolder(ProjectFileKind::Art, "sounds") == "art"); // art elsewhere is no texture
    CHECK(importFolder(ProjectFileKind::Sound, "sounds/fruit") == "sounds/fruit");
    CHECK(importFolder(ProjectFileKind::Music, "") == "sounds/music");
    CHECK(importFolder(ProjectFileKind::Music, "sounds") == "sounds");
    CHECK(importFolder(ProjectFileKind::Scene, "scenes/old") == "scenes"); // no subfolders
    CHECK(importFolder(ProjectFileKind::Map, "") == "maps");
    CHECK(importFolder(ProjectFileKind::Script, "art") == "source");
    CHECK(importFolder(ProjectFileKind::Text, "notes") == "notes");
}

TEST(importing_copies_renames_and_never_overwrites)
{
    const ImportFolders f("dl_import_copy");
    write(f.outside / "Robot.PNG", "robot");
    write(f.outside / "jump.wav", "jump");
    FileImportResult r = importFiles(f.project.generic_string(), {f.out("Robot.PNG"), f.out("jump.wav")}, "art/characters");
    CHECK(r.errors.empty() && r.copied.size() == 2);
    CHECK(read(f.project / "art/characters/robot.png") == "robot");
    CHECK(read(f.project / "sounds/jump.wav") == "jump");
    CHECK(mentions(r.notes, "imported as art/characters/robot.png"));

    // The same file again: not copied twice. A different one of that name: "_2".
    r = importFiles(f.project.generic_string(), {f.out("Robot.PNG")}, "art/characters");
    CHECK(r.copied.empty() && mentions(r.notes, "already in the project"));
    write(f.outside / "Robot.PNG", "another robot");
    r = importFiles(f.project.generic_string(), {f.out("Robot.PNG")}, "art/characters");
    CHECK(r.copied.size() == 1 && r.copied[0] == "art/characters/robot_2.png");
    CHECK(read(f.project / "art/characters/robot.png") == "robot");
}

TEST(an_imported_map_brings_its_tile_sets_and_images)
{
    const ImportFolders f("dl_import_map");
    write(f.outside / "Level 1.tmj", R"({"tilesets": [{"firstgid": 1, "source": "tiles.tsj"},
                                                       {"firstgid": 99, "image": "../shared/props.png"}]})");
    write(f.outside / "tiles.tsj", R"({"image": "img/tiles.png"})");
    write(f.outside / "img/tiles.png", "tiles");
    FileImportResult r = importFiles(f.project.generic_string(), {f.out("Level 1.tmj")}, "");
    CHECK(r.copied.size() == 1 && r.copied[0] == "maps/level_1.tmj");
    CHECK(fs::exists(f.project / "maps/tiles.tsj"));
    CHECK(read(f.project / "maps/img/tiles.png") == "tiles");
    CHECK(mentions(r.notes, "../shared/props.png, outside its folder"));
}

TEST(an_imported_model_goes_to_models_and_brings_its_buffers_and_images)
{
    const ImportFolders f("dl_import_model");
    CHECK(importFolder(ProjectFileKind::Model, "") == "models");
    CHECK(importFolder(ProjectFileKind::Model, "models/props") == "models/props");
    CHECK(importFileName("2 Trees.glb") == "_2_trees.glb"); // a model names a scene
    write(f.outside / "Ship.gltf", R"({"buffers": [{"uri": "Ship.bin"}, {"uri": "data:application/octet-stream;base64,AAAA"}],
                                        "images": [{"uri": "tex/hull%20paint.png"}]})");
    write(f.outside / "Ship.bin", "bin");
    write(f.outside / "tex/hull paint.png", "paint");
    write(f.outside / "Crate.glb", "glb");
    FileImportResult r = importFiles(f.project.generic_string(), {f.out("Ship.gltf"), f.out("Crate.glb")}, "");
    CHECK(r.errors.empty() && r.copied.size() == 2);
    CHECK(fs::exists(f.project / "models/ship.gltf"));
    CHECK(read(f.project / "models/Ship.bin") == "bin");         // under the name the .gltf says
    CHECK(read(f.project / "models/tex/hull paint.png") == "paint");
    CHECK(read(f.project / "models/crate.glb") == "glb");
}

TEST(an_imported_folder_keeps_its_name_and_sorts_by_kind)
{
    const ImportFolders f("dl_import_folder");
    write(f.outside / "Enemies/bat.aseprite", "bat");
    write(f.outside / "Enemies/sfx/Bat Hit.wav", "hit");
    write(f.outside / "Enemies/.hidden", "x");
    FileImportResult r = importFiles(f.project.generic_string(), {f.out("Enemies")}, "");
    CHECK(r.errors.empty() && r.copied.size() == 2);
    CHECK(read(f.project / "art/enemies/bat.aseprite") == "bat");
    CHECK(read(f.project / "sounds/enemies/sfx/bat_hit.wav") == "hit");
}

TEST(importing_refuses_what_the_build_cant_read)
{
    const ImportFolders f("dl_import_refuse");
    write(f.outside / "level.tmx", "<map/>");
    write(f.outside / "song.mp3", "mp3");
    write(f.project / "art/in.png", "in");
    const FileImportResult r = importFiles(f.project.generic_string(),
                                           {f.out("level.tmx"), f.out("song.mp3"), (f.project / "art/in.png").generic_string()}, "");
    CHECK(r.copied.empty() && r.errors.size() == 3);
    CHECK(mentions(r.errors, "Export As .tmj") && mentions(r.errors, ".wav or .ogg") && mentions(r.errors, "already in the project"));
}

TEST(files_dropped_on_files_keep_their_names_and_formats)
{
    ImportFolders f("duality_import_packed");
    write(f.outside / "Harbour Map.PNG", "png");
    write(f.outside / "Old Levels" / "Level-1.tmx", "tmx");
    const FileImportResult r =
        importFiles(f.project.generic_string(), {f.out("Harbour Map.PNG"), f.out("Old Levels")}, "files/Extra");
    CHECK(r.errors.empty());
    CHECK(read(f.project / "files/Extra/Harbour Map.PNG") == "png");
    CHECK(read(f.project / "files/Extra/Old Levels/Level-1.tmx") == "tmx");
    CHECK(!fs::exists(f.project / "art"));

    // A different file under a name that is taken gets a number, its extension as it was.
    write(f.outside / "Harbour Map.PNG", "other");
    CHECK(importFiles(f.project.generic_string(), {f.out("Harbour Map.PNG")}, "files/Extra").errors.empty());
    CHECK(read(f.project / "files/Extra/Harbour Map_2.PNG") == "other");
}
