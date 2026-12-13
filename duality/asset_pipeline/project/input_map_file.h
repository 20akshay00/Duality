// InputMapFile: a game's input.json as data, read and written. PC only (duality/asset_pipeline/):
// the build's converter (input_converter.h) reads it, the editor's Project Settings edit it.
//
//     // Comments before the opening brace are kept when the editor writes the file.
//     {
//       "jump": ["A", "Up"],      // an action of the game's: DS buttons by name
//       "ui_accept": ["A"]        // a built-in action, bound to other buttons
//     }
//
// Actions keep the file's order. Buttons: A B X Y L R Start Select Up Down Left Right Mic.

#pragma once

#include "duality/core/memory/engine_limits.h" // DL_INPUT_ACTIONS

#include <string>
#include <vector>

struct InputActionBinding
{
    std::string name;                 // letters, digits and '_'
    std::vector<std::string> buttons; // button names, at least one
};

struct InputMapFile
{
    std::string leadingComment; // the text before '{', kept as written ("" for none)
    std::vector<InputActionBinding> actions;

    // The action named `name`, or nullptr.
    const InputActionBinding *find(const std::string &name) const;
};

// The DS buttons by the names input.json uses, in the order the editor lists them.
const std::vector<std::string> &inputButtonNames();

// The engine's built-in actions (core/input/input.cpp) with their buttons; a test keeps
// this list equal to the engine's.
const std::vector<InputActionBinding> &builtInInputActions();

// The most actions a game can have, the built-in ones included (DL_INPUT_ACTIONS: the game's own
// value in the build's tools, which are compiled with its limits; the default elsewhere).
constexpr int MAX_INPUT_ACTIONS = DL_INPUT_ACTIONS;

// Reads input.json's text. False, with every problem in `errors` ("jump: unknown button
// \"Z\" ..."), if it isn't valid; `out` then holds what could be read. `maxActions`: the
// project's limit (the editor passes project.json's).
bool readInputMapFile(const std::string &text, InputMapFile &out, std::vector<std::string> &errors,
                      int maxActions = MAX_INPUT_ACTIONS);

// The file's text: the leading comment, then one action per line.
std::string writeInputMapFile(const InputMapFile &map);

// A problem with an action name ("" if it is fine): empty, a character other than letters,
// digits and '_', or the name of another action in `map` (`except`: its own index).
std::string inputActionNameProblem(const InputMapFile &map, const std::string &name, int except = -1);
