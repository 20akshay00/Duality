// FileImport: files dragged from the system's file manager onto the editor, copied into
// the project where the build looks for them (docs/editor-plan.md, section 5.8):
//
//   robot.aseprite, *.png          art/            (a Texture; the build reads art/ only)
//   *.wav, *.ogg                   sounds/
//   *.xm, *.it, *.s3m, *.mod       sounds/music/
//   *.tmj, *.tsj                   maps/
//   *.glb, *.gltf                  models/
//   *.font.json, *.bdf             fonts/
//   *.scene.json                   scenes/         (no subfolders: the build reads none)
//   *.h, *.hpp, *.cpp              source/
//   anything else                  the folder it was dropped on
//   anything dropped on files/     there, under its own name (the game reads it by that name)
//
// Dropped on a folder of the FileSystem panel, a file goes there if that folder is under
// its kind's home ("art/characters" for art), else to the home. A dropped folder brings
// its files, each by its kind, under a subfolder of the same name.
//
// Names are made safe for the build: lower case, spaces and dashes become '_', anything
// but letters, digits and '_' goes ("Robot Walk-2.PNG" -> "robot_walk_2.png"); a scene, map
// or model name can't start with a digit (it names a C++ identifier). A name already taken by
// a different file gets "_2", "_3"; the same file again isn't copied twice.
//
// What a file refers to comes along, under its old name next to it: a map's tile sets
// and their images, a tile set's image, a font's .bdf, a .gltf's buffers (.bin) and images
// (a .glb holds its own). A reference that leaves the file's
// folder ("../tiles.png") isn't followed: a note says to copy it and fix the path.
//
// Formats the build can't read are refused with what to do instead (.tmx: export .tmj
// from Tiled). Nothing is overwritten and nothing outside the project is changed.
//
// Plain C++ (no SDL, no ImGui), tested in tests/editor/project/.

#pragma once

#include "editor/project/game_folder/project_files.h"

#include <string>
#include <vector>

struct FileImportResult
{
    std::vector<std::string> copied; // project paths of the files dropped (not what they brought)
    std::vector<std::string> notes;  // renames, files already there, references not followed
    std::vector<std::string> errors; // refused or failed
};

// The name a dropped file gets ("Robot Walk.PNG" -> "robot_walk.png").
std::string importFileName(const std::string &name);
// The folder a file of `kind` dropped on `dropFolder` ("" for none) goes to ("art/characters").
std::string importFolder(ProjectFileKind kind, const std::string &dropFolder);

// Copy `sources` (absolute paths, UTF-8: files or folders) into the project at
// `projectFolder`, dropped on `dropFolder` (a project path, "" for none).
FileImportResult importFiles(const std::string &projectFolder, const std::vector<std::string> &sources,
                             const std::string &dropFolder);
