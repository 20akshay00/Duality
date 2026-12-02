// The scene converter: a scene file (JSON) -> the binary the DS loads. PC only.
//
// It checks the file against the registry of the program it is linked into
// (the game's own build of the engine + game code, see tools/dlscene), so it
// knows exactly the game's node types, properties, enums and textures. Every
// problem is reported, each with the node it concerns and, for misspellings,
// the closest valid name. Walkthrough: docs/scenes.html, sections 3 and 6.
//
// Scene file format (Godot's .tscn shape in JSON syntax; // comments allowed):
//
//     { "nodes": [
//         { "name": "Demo", "type": "Demo" },                       // the root: no parent
//         { "name": "Sun",  "type": "Sprite2D", "parent": ".",       // "." = the root
//           "props": { "texture": "arrow", "position": [128, 96] } },
//         { "name": "Moon", "type": "Sprite2D", "parent": "Sun",     // a path from the root
//           "props": { "scale": [0.5, 0.5], "zIndex": 1 } } ],
//       "connections": [                                             // optional
//         { "from": "Sun", "signal": "clicked", "to": ".", "method": "onSunClicked" } ] }
//
// Connections: paths from the root ("." is the root); the signal (DL_SIGNAL)
// and the method (DL_METHOD) must take exactly the same argument types.
//
// Instances (Godot's instanced scenes; docs/scenes.html, section 8): a node with
// "instance" instead of "type" is another scene, placed here:
//
//     { "name": "Coin1", "instance": "coin", "parent": ".",
//       "props": { "position": [40, 80] },              // on the instance's root
//       "overrides": { "Sprite": { "frame": 2 } } }     // on its other nodes, by path
//
// The converter copies the scene's nodes in (the binary format has no instances;
// the loader sees ordinary nodes): its root takes this node's name and parent,
// its other nodes follow under it ("Coin1/Sprite"), its connections come along.
// Later nodes, NodeRefs and connections may name nodes inside an instance by path.
// The first node may be an instance too: the scene then extends that one (Godot's
// inherited scenes). A scene can't contain itself, directly or not.
//
// Values: int -> integer; bool -> true/false; fx12 -> number; Vector2 -> [x, y];
// angle -> degrees; enum -> value name; Texture -> texture name; NodeRef ->
// path relative to the node ("../gun/barrel"); Scene -> scene name ("fruit");
// String -> text; Color -> "#rrggbb" (rounded to 5 bits per channel); Font ->
// font name ("ark12"); Sound -> sound name ("music/dark").

#pragma once

#include "duality/core/color.h"
#include "duality/platform/screen_plan.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// Another scene's source (its JSON) by name, for instances; nullopt if there is none.
using SceneSource = std::function<std::optional<std::string>(const std::string &name)>;

struct ConvertResult
{
    std::vector<uint8_t> bytes;      // the binary scene, if there were no errors
    std::vector<std::string> errors; // "node path: message"
    bool ok() const { return errors.empty(); }
};

// `sceneNames`: every scene of the game, to check Scene properties against
// (empty: any name is accepted; the loader still checks).
// `fontNames`: every font of the game, to check Font properties against
// (empty: the fonts compiled into this program, Font::first()).
// `artNames`: the game's imported textures (art/), which this program may not
// contain; Texture properties may name these or any texture compiled in.
// `soundNames`: the game's sounds (sounds/), checked by Sound properties (empty: the
// sounds compiled into this program, audio::bank()).
// `mapNames`: the game's tile map layers (maps/: "level1/Ground"); TileMap properties
// may name these or any TileMapData compiled into this program.
// `sources`: the scenes instances may name (none: an instance is an error).
ConvertResult convertScene(const std::string &json, const std::vector<std::string> &sceneNames = {},
                           const std::vector<std::string> &fontNames = {},
                           const std::vector<std::string> &artNames = {},
                           const std::vector<std::string> &soundNames = {},
                           const std::vector<std::string> &mapNames = {}, const SceneSource &sources = {});

// The editor's mode (the loader's "editor mode", docs/editor-plan.md, section 4.5):
// the same conversion for a program that runs no game code, which knows the game's
// types only as data (game_type_table.h). Unlike convertScene:
//   - a game type becomes its nearest type registered here (Walker -> CharacterBody2D);
//     its own properties are left out (they stay in the file), its engine ones set;
//   - a mistake is reported in `errors` and left out, and the rest is still written:
//     `bytes` hold the scene whenever its root could be made (an unknown type becomes
//     a Node2D); only a file that isn't a scene at all gives no bytes;
//   - NodeRef paths, Scene and Sound values, and connections are checked, never set: no
//     game code runs to use them, and the editor registers no scenes and plays no sound.
// Load the bytes into a SceneTree in editor mode (SceneTree::setEditorMode).
class GameTypeTable;
ConvertResult convertSceneForEditor(const std::string &json, const GameTypeTable &gameTypes,
                                    const std::vector<std::string> &sceneNames = {},
                                    const std::vector<std::string> &fontNames = {},
                                    const std::vector<std::string> &artNames = {},
                                    const std::vector<std::string> &soundNames = {},
                                    const std::vector<std::string> &mapNames = {}, const SceneSource &sources = {});

// The project's screen plan (project.json's "screenPlan"; the standard plan without one): what a
// scene without its own "screenPlan" gets. loadProjectScreenPlan reads it from a game folder's
// project.json (true, and the standard plan, if there is none; false, with errors, if invalid),
// and the project's VRAM recipe with it ("vramRecipe"; the 2D one without).
void setProjectScreenPlan(const ScreenPlan &plan);
const ScreenPlan &projectScreenPlan();
void setProjectVramRecipe(const VramRecipe &recipe);
const VramRecipe &projectVramRecipe();
bool loadProjectScreenPlan(const std::string &folder, std::vector<std::string> &errors);

// "#rrggbb" (opaque) or "#rrggbbaa" -> a Color, each channel rounded to 5 bits, the
// alpha kept as it is; overbright with "+rrggbb" after it (the part above 1: Color::boost).
// False if malformed.
bool parseColor(const std::string &text, Color &color);
// The other way: "#rrggbb" when opaque, else "#rrggbbaa", then "+rrggbb" if overbright; each
// 5-bit channel spread over 8 bits (31 -> ff).
std::string colorText(Color color);

// Everything the editor needs to know about this program's registry, as JSON:
// types (base, properties with type and default value), enums, textures.
std::string registryJson();
