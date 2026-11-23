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
//         { "name": "demo", "type": "Demo" },                       // the root: no parent
//         { "name": "sun",  "type": "Sprite2D", "parent": ".",       // "." = the root
//           "props": { "texture": "arrow", "position": [128, 96] } },
//         { "name": "moon", "type": "Sprite2D", "parent": "sun",     // a path from the root
//           "props": { "scale": [0.5, 0.5], "z": 1 } } ],
//       "connections": [                                             // optional
//         { "from": "sun", "signal": "clicked", "to": ".", "method": "onSunClicked" } ] }
//
// Connections: paths from the root ("." is the root); the signal (DL_SIGNAL)
// and the method (DL_METHOD) must take exactly the same argument types.
//
// Values: int -> integer; bool -> true/false; fx12 -> number; Vec2 -> [x, y];
// angle -> degrees; enum -> value name; Texture -> texture name; NodeRef ->
// path relative to the node ("../gun/barrel"); Scene -> scene name ("fruit").

#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct ConvertResult
{
    std::vector<uint8_t> bytes;      // the binary scene, if there were no errors
    std::vector<std::string> errors; // "node path: message"
    bool ok() const { return errors.empty(); }
};

// `sceneNames`: every scene of the game, to check Scene properties against
// (empty: any name is accepted; the loader still checks).
ConvertResult convertScene(const std::string &json, const std::vector<std::string> &sceneNames = {});

// Everything the editor needs to know about this program's registry, as JSON:
// types (base, properties with type and default value), enums, textures.
std::string registryJson();
