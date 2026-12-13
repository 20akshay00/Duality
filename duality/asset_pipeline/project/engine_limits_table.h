// The engine's limits as data, for the tools: what project.json's "limits" may set (each one a
// macro in duality/core/memory/engine_limits.h, its default taken from there), with the range the
// editor and dlproject accept, what one more costs on the DS, and the help the editor shows. And
// the hardware's own limits, which no setting changes, so the editor can show them beside.
//
// A new limit: its macro in engine_limits.h, its row in engine_limits_table.cpp.

#pragma once

#include <string>
#include <vector>

struct EngineLimit
{
    const char *key;   // project.json's name in "limits": "sceneMemory"
    const char *macro; // the engine's: "DL_SCENE_MEMORY"
    const char *group; // the editor's heading
    const char *label; // the editor's name for it (panics name it too)
    int defaultValue, minValue, maxValue;
    int step;          // values are multiples of it (1 for most)
    int ramBytes;      // DS RAM one more takes, reserved when the program starts (0: none)
    int stackBytes;    // DS stack one more takes while the frame is drawn (the stack is 16 KB)
    bool everyGame;    // shown first, outside Advanced: the limits most games meet
    const char *help;  // what it limits, what happens past it, what raising it costs
};

// In the order the editor shows them, grouped.
const std::vector<EngineLimit> &engineLimits();
const EngineLimit *findEngineLimit(const std::string &key); // nullptr if there is none

// "": the value is allowed; else why not ("between 16 and 4096", "a multiple of 32").
std::string engineLimitProblem(const EngineLimit &limit, long long value);

struct HardwareLimit
{
    const char *label;
    int value;
    const char *why;
};
const std::vector<HardwareLimit> &hardwareLimits();
