// Script templates: the files "Attach script" writes (docs/editor-plan.md, section 5.4).
//
// In duality a script is a C++ class derived from a node type and registered with
// DL_TYPE. Attaching one to a node writes the class, one class per file, as
// `source/NAME.h` and `source/NAME.cpp` (NAME in snake_case: PlayerShip ->
// player_ship), with empty ready() and process(), then sets the node's type to it.
// The base's header is included the way game code includes it: an engine type's as
// "duality/nodes/...", a game type's by its path from the new files' folder.
//
// Plain C++ (no SDL, no ImGui): the names, the checks and the texts, tested in
// tests/editor/project/. The app writes the files and opens them.

#pragma once

#include <string>

class TypeCatalog;
struct CatalogType;

struct ScriptFiles
{
    std::string headerPath, sourcePath; // from the project folder: "source/player_ship.h"
    std::string header, source;         // their text
    int classLine = 0;                  // the header's `class` line, from 1
    int readyLine = 0;                  // the source's ready() line
};

// "player_ship" or "player ship" -> "PlayerShip"; "coin_2" -> "Coin2"; "" if nothing is left.
std::string scriptClassName(const std::string &nodeName);
// "PlayerShip" -> "player_ship"; "HUDLabel" -> "hud_label"; "Sprite2D" -> "sprite2d".
std::string scriptFileStem(const std::string &className);

// Why `name` can't be a new class ("" if it can): not a C++ identifier, a keyword, or
// a type the game or the engine already has.
std::string scriptClassProblem(const std::string &name, const TypeCatalog &catalog);
// Why the files can't go in `folder` ("" if they can): it must be source/ or a folder
// inside it (the build compiles source/ only), written from the project folder.
std::string scriptFolderProblem(const std::string &folder);
// The #include for deriving from `base` in files in `folder`; "" with `problem` set if
// there's none (its declaration isn't known, or is in a .cpp, which can't be included).
std::string scriptBaseInclude(const CatalogType &base, const std::string &folder, std::string &problem);

// The two files. `include` from scriptBaseInclude.
ScriptFiles scriptFiles(const std::string &className, const std::string &baseName, const std::string &include,
                        const std::string &folder);
