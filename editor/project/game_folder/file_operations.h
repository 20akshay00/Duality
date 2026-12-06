// FileOperations: the FileSystem panel's new folder, rename and move (docs/editor-plan.md,
// section 5.8; delete is the app's: to the system's recycle bin). A rename or move changes
// the name scenes give an asset ("characters/robot" -> "characters/hero"), so, as Godot
// does, the scene files that name it are updated too:
//
//   art          "texture"-like properties (those of type Texture)
//   sounds       properties of type Sound
//   fonts        properties of type Font
//   scenes       "instance": "name", and properties of type Scene
//   maps         "instance": "name" (its scene), and TileMap properties ("level1/Front")
//
// in each node's "props" and in instances' "overrides". Game code isn't edited (a wrong
// edit to C++ costs more than a fix by hand): the source files that still quote an old
// name are listed instead.
//
// Plain C++ (no SDL, no ImGui), tested in tests/editor/project/.

#pragma once

#include "editor/project/game_folder/project_files.h"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

// Can a file or folder be called `name`? "" if so, else why not.
std::string fileNameProblem(const std::string &name);

// Each returns the new path (from the project folder), or "" with `error` set.
std::string makeProjectFolder(const std::string &projectFolder, const std::string &parent, const std::string &name,
                              std::string &error);
std::string renameProjectEntry(const std::string &projectFolder, const std::string &path, const std::string &newName,
                               std::string &error);
std::string moveProjectEntry(const std::string &projectFolder, const std::string &path, const std::string &toFolder,
                             std::string &error);

// One asset whose name changed.
struct AssetRename
{
    ProjectFileKind kind;
    std::string from, to; // the names scenes use
};

// The assets a move of `fromPath` to `toPath` renames (a folder: every asset inside),
// worked out from the files now at `toPath` (call after the move).
std::vector<AssetRename> assetRenames(const std::string &projectFolder, const std::string &fromPath,
                                      const std::string &toPath);

// The property names of each asset type ("Texture" -> {"texture", ...}), from the types.
using AssetProperties = std::map<std::string, std::set<std::string>>;

// A scene file's text with the renames applied, or nullopt if it names none of them.
std::optional<std::string> renameInScene(const std::string &sceneText, const std::vector<AssetRename> &renames,
                                         const AssetProperties &properties);

// Applies the renames to every scenes/*.scene.json on disk; the scenes changed (names).
std::vector<std::string> renameInScenes(const std::string &projectFolder, const std::vector<AssetRename> &renames,
                                        const AssetProperties &properties);

// The source files (from the project folder) that quote an old name ("robot").
std::vector<std::string> sourcesQuoting(const std::string &projectFolder, const std::vector<AssetRename> &renames);
