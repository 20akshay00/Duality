// SceneFile: a scene file (scenes/NAME.scene.json) as data, and its one canonical
// text. PC only (duality/asset_pipeline/). The editor reads and writes scenes through it,
// so every tool writes identical text for identical data and a diff shows only
// real changes (docs/editor-plan.md, section 4.8).
//
// Reading keeps what a person wrote besides the data:
//   - comments: the lines before each node (or connection) stay with it; comments
//     inside a node, or after its last value, move to just above it; the comments
//     before "nodes" are the file's header, those after the last node its trailer;
//   - blank lines between nodes (one blank line, however many there were);
//   - the order of each node's properties (a new property goes after the others).
//
// Writing (canonical): two-space indent; one node per line, a node's keys in the
// order name, type, instance, parent, props, overrides (then any others, as read);
// a line longer than LINE_WIDTH breaks before "props" / "overrides", and a long
// props object wraps between entries, aligned under its first entry. Numbers are
// written as read (128, 2.5). Connections, if any, follow the nodes, one per line.
//
//     SceneFile file;
//     std::string error;
//     if (!readSceneFile(text, file, error)) { ... }
//     file.nodes[2].value["props"]["position"] = {64, 32};
//     std::string out = writeSceneFile(file);

#pragma once

#include "third_party/nlohmann/json.hpp"

#include <string>
#include <vector>

// nlohmann's json with keys kept in the order they were read or added.
using OrderedJson = nlohmann::ordered_json;

// One node or connection, with the comments written above it.
struct SceneFileEntry
{
    std::vector<std::string> comments; // each a line's text after "//" (block comments split into lines)
    bool blankBefore = false;          // a blank line separates it from the entry before
    OrderedJson value;                 // the object itself
};

struct SceneFile
{
    std::vector<std::string> header;  // comments before "nodes" (and before the opening brace)
    OrderedJson settings = OrderedJson::object(); // "layout", "screen", "screenPlan", "vramRecipe" (scene_data.h): written first
    std::vector<SceneFileEntry> nodes;
    std::vector<std::string> nodesTrailer;       // comments after the last node
    std::vector<std::string> connectionsHeader;  // comments before "connections"
    std::vector<SceneFileEntry> connections;
    std::vector<std::string> connectionsTrailer; // comments after the last connection
    std::vector<std::string> trailer;            // comments at the end of the file
};

constexpr int LINE_WIDTH = 120;

// Reads a scene file's text. False, with a message in `error`, if it isn't JSON
// (with comments) of the form { "layout": ..., "screen": ..., "nodes": [ {...}, ... ],
// "connections": [ ... ] } (the settings optional).
// Whether the nodes make sense is the converter's question (scene_converter.h).
bool readSceneFile(const std::string &text, SceneFile &out, std::string &error);

// The canonical text, ending in a newline.
std::string writeSceneFile(const SceneFile &file);

// A value as the writer puts it on one line: [1, 2], { "a": 1 }, "text", 2.5.
std::string compactJson(const OrderedJson &value);

// readSceneFile + writeSceneFile. Returns "" and sets `error` if it can't be read.
std::string canonicalSceneText(const std::string &text, std::string &error);
