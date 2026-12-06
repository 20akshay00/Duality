// The input-map converter: a game's input.json -> a generated .cpp that binds its
// actions at start-up (core/input/input.h). PC only, run by dlscene.
//
//     // input.json, beside the game's Makefile (optional; comments allowed)
//     { "jump": ["A", "Up"], "ui_accept": ["A"] }
//
// Each key is an action (a new one, or a built-in one rebound); each value lists
// DS buttons by name: A B X Y L R Start Select Up Down Left Right Mic. The output
// holds one input::ActionRegistration per action.

#pragma once

#include "duality/asset_pipeline/project/generated_cpp.h"

#include <string>
#include <vector>

// Converts the file's text (`path` is for messages). On success returns true and
// sets `cpp`; otherwise fills `errors` ("input.json: ...") and returns false.
bool convertInputMap(const std::string &path, const std::string &json, std::string &cpp,
                     std::vector<std::string> &errors);

// The output when a game has no input.json: binds nothing.
std::string emptyInputMap();

// The input run: the game's input.json into the generated input.cpp; no file (an empty `path`, or
// one that doesn't exist) binds nothing.
GeneratedCpp makeInputCpp(const std::string &path);
