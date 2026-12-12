// FileOperations: the FileSystem panel's new folder, rename and move (docs/editor-plan.md,
// sections 5.8 and 11, P4; delete is the app's: to the system's recycle bin). A rename or
// move changes the name scenes give an asset ("characters/robot" -> "characters/hero"), so,
// as Godot does, what names it is updated too:
//
//   art          properties of type Texture; materials' "albedoTexture", effects' "texture"
//   sounds       properties of type Sound
//   fonts        properties of type Font
//   materials    properties of type Material
//   scenes       "instance": "name", properties of type Scene; project.json's start scenes
//   maps         as scenes, and TileMap properties ("level1/Front")
//   models       as scenes, and the names inside it ("sky/Dome"): Mesh, Material, Texture
//                and CollisionMesh properties, materials' "albedoTexture"
//
// in each node's "props" and in instances' "overrides". An effect's own rename isn't followed
// (Particles3D's "effect" is a String property). A file's companions move with it:
// its NAME.import.json, and a model's materials/NAME/ folder. Game code isn't edited (a
// wrong edit to C++ costs more than a fix by hand): the source files that still quote an
// old name are listed instead.
//
// Plain C++ (no SDL, no ImGui), tested in tests/editor/project/.

#pragma once

#include "editor/project/game_folder/project_files.h"

#include "duality/asset_pipeline/scenes/scene_file.h"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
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

// The assets (paths) a move of `fromPath` to `toPath` would leave without a name, or with
// another kind (art out of art/, a scene into a subfolder of scenes/): the app refuses it.
// Call before the move.
std::vector<std::string> assetsLosingNames(const std::string &projectFolder, const std::string &fromPath,
                                           const std::string &toPath);

// Moves what goes with a file just moved from `fromPath` to `toPath`: its .import.json,
// and a model's materials/NAME/ folder. Each companion moved, as {from, to}; one whose
// place is taken stays (in `notes`).
std::vector<std::pair<std::string, std::string>> moveCompanions(const std::string &projectFolder,
                                                                const std::string &fromPath, const std::string &toPath,
                                                                std::vector<std::string> &notes);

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

// The property names of each asset type ("Texture" -> {"texture", ...}), from the types:
// Texture, Sound, Font, Scene, TileMap, Mesh, Material, CollisionMesh.
using AssetProperties = std::map<std::string, std::set<std::string>>;

// Applies the renames to a scene; true if it named any of them.
bool renameInSceneFile(SceneFile &file, const std::vector<AssetRename> &renames, const AssetProperties &properties);
// A scene file's text with the renames applied, or nullopt if it names none of them.
std::optional<std::string> renameInScene(const std::string &sceneText, const std::vector<AssetRename> &renames,
                                         const AssetProperties &properties);

// Applies the renames to every scenes/*.scene.json on disk but those in `skip` (paths from
// the project folder: the open scenes, which take them in memory); the scenes changed (names).
std::vector<std::string> renameInScenes(const std::string &projectFolder, const std::vector<AssetRename> &renames,
                                        const AssetProperties &properties, const std::set<std::string> &skip = {});

// A material file's, an effect file's or project.json's text with the renames applied, or
// nullopt if it names none of them. Only the values change: comments and layout stay.
std::optional<std::string> renameInMaterial(const std::string &text, const std::vector<AssetRename> &renames);
std::optional<std::string> renameInEffect(const std::string &text, const std::vector<AssetRename> &renames);
std::optional<std::string> renameInProjectSettings(const std::string &text, const std::vector<AssetRename> &renames);
// All three on disk (materials/**/*.material.json, effects/**/*.effect.json, project.json);
// the files changed (paths).
std::vector<std::string> renameInAssetFiles(const std::string &projectFolder, const std::vector<AssetRename> &renames);

// The source files (from the project folder) that quote an old name ("robot").
std::vector<std::string> sourcesQuoting(const std::string &projectFolder, const std::vector<AssetRename> &renames);
