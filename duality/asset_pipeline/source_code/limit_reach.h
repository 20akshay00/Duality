// The source files an engine limit reaches (PC-only, used by dllimits): those that name its macro
// (duality/core/memory/engine_limits.h) or include, through any number of headers, a file that does. Only
// they are compiled differently when a game changes the limit, so a game with limits of its own compiles
// those and shares every other engine object (duality.mk).
//
// A file missed here would be compiled with another size for a class than the rest of the game, which
// corrupts memory without a message, so every doubt counts as reached: an #include or a name in a skipped
// #if or a /* */ comment counts, and a macro that engine_limits.h doesn't have reaches every file.
// tools/check_limit_reach.sh compares the answer with the compiler's.

#pragma once

#include <map>
#include <set>
#include <string>

// `files`: path from the engine's folder ("duality/core/hash.h") -> text; `macros`: "DL_LABELS", ...
// Returns the paths reached, headers too.
std::set<std::string> filesReachedByLimits(const std::map<std::string, std::string> &files,
                                           const std::set<std::string> &macros);
