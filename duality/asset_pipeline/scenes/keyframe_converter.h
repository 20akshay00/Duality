// Keyframe animations: animations/NAME.anim.json -> KeyframeAnimation entries in a generated .cpp
// (nodes/tree/keyframe_animation.h; site/internals/gameplay-helpers.md, "Keyframe animations"). The editor's
// Animation panel writes these files; they can be written by hand too:
//
//     { "animations": [
//         { "name": "Open", "length": 1.5, "loop": false,
//           "tracks": [
//             { "node": "LeftDoor", "type": "Sprite2D", "property": "position",
//               "keys": [ { "time": 0, "value": [40, 96], "trans": "Cubic", "ease": "Out" },
//                         { "time": 1.5, "value": [8, 96] } ] },
//             { "node": "Creak", "type": "AudioStreamPlayer", "method": "play",
//               "keys": [ { "time": 0.25 } ] } ] } ] }
//
// The library is the file's path under animations/ without ".anim.json" ("doors/castle"); an
// animation is "LIBRARY/NAME". Times and the length are seconds, rounded to whole frames (60 a
// second). A track names its node by path from the AnimationPlayer's parent ("." the parent itself)
// and the node's type, so values are checked here, against the registry, whichever scene plays the
// file; "step": true sets each key's value without blending. Values are written as in scene files,
// angles in degrees but not wrapped (0 to 720 turns twice). Here because it needs the registry
// (scene files' value notation), like the scene run.

#pragma once

#include "duality/asset_pipeline/project/generated_cpp.h"
#include "duality/nodes/tree/keyframe_animation.h"

#include <string>
#include <vector>

struct ConvertedKeyframeTrack
{
    std::string path, type, member; // member: the property's or method's name
    KeyframeTrackKind kind = KeyframeTrackKind::Value;
    PackedKind packed = PackedKind::Int;
    std::vector<Keyframe> keys;
};

struct ConvertedKeyframeAnimation
{
    std::string name; // "LIBRARY/NAME"
    int length = 1;   // frames
    bool loop = false;
    std::vector<ConvertedKeyframeTrack> tracks;
};

// The .anim.json files under `root`, sorted; and a file's library name.
std::vector<std::string> findKeyframeFiles(const std::string &root);
std::string keyframeLibraryName(const std::string &root, const std::string &path);

// One file's animations, appended to `out`; problems appended to `errors` as "path: error: ...".
// False if there were any.
bool parseKeyframeFile(const std::string &path, const std::string &text, const std::string &library,
                       std::vector<ConvertedKeyframeAnimation> &out, std::vector<std::string> &errors);

std::string keyframesToCpp(const std::vector<ConvertedKeyframeAnimation> &animations);

// The run: every file under `root` -> keyframes.cpp.
GeneratedCpp makeKeyframesCpp(const std::string &root);
