// ProjectFiles: the game folder as the FileSystem panel shows it (docs/editor-plan.md,
// section 5.8): folders and files as a tree, each file with its kind (for its icon and
// what a double-click or a drag does) and, for an asset, the name scenes give it:
//
//   art/characters/robot.aseprite   Art      "characters/robot"   (a Texture property)
//   scenes/world.scene.json         Scene    "world"              (an instance, a Scene property)
//   maps/level1.tmj                 Map      "level1"             (its scene's name)
//   sounds/fruit/catch.wav          Sound    "fruit/catch"        (a Sound property)
//   sounds/music/theme.xm           Music    "music/theme"
//   fonts/ark10.font.json           Font     "ark10"              (a Font property)
//   source/walker.h                 Script
//   files/letters/harbour.txt       Packed   (read by scripts: rom::read("letters/harbour.txt", ...))
//
// Kinds follow the extension, except under files/, whose files the build doesn't look into; a name only inside the asset's folder (a PNG outside art/
// is no texture). Left out: build/, names starting with '.', ROMs and save files.
//
// Plain C++ (no SDL, no ImGui), tested in tests/editor/project/.

#pragma once

#include <string>
#include <vector>

enum class ProjectFileKind
{
    Folder,
    Scene,
    Script,
    Art,
    Map,
    TileSet,
    Model, // a glTF model (.glb, .gltf): directly in models/, also a scene
    Sound,
    Music,
    Font,
    Material, // materials/NAME.material.json (a StandardMaterial3D)
    Project, // project.json
    Input,   // input.json
    Story,   // an ink story (.ink): directly in dialogue/ a story, in a subfolder a part stories INCLUDE
    Text,    // other .json, .md, .txt
    Packed,  // anything under files/: packed into the ROM as it is (platform/rom.h)
    Other,
};

struct ProjectFileEntry
{
    std::string name;      // "robot.aseprite"
    std::string path;      // from the project folder, '/' separators: "art/characters/robot.aseprite"
    ProjectFileKind kind = ProjectFileKind::Other;
    std::string assetName; // how scenes name it ("characters/robot"); "" if they don't
    std::vector<ProjectFileEntry> children; // a folder's: folders first, then files, by name
};

// The kind of a file, from its path in the project ("art/robot.png").
ProjectFileKind projectFileKind(const std::string &path);
// The name scenes give the file at `path` ("characters/robot"), or "".
std::string projectAssetName(const std::string &path, ProjectFileKind kind);

// The project folder (UTF-8) as a tree; its root is the folder itself (name "", path "").
ProjectFileEntry scanProjectFiles(const std::string &folder);

// Does `entry` or anything below it have `filter` in its name (case-insensitive)?
bool projectFileMatches(const ProjectFileEntry &entry, const std::string &filter);
