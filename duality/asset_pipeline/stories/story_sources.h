// Story sources: a game's dialogue/ folder made ready for inklecate (docs/game-features-plan.md, F10b).
// PC only: dlscene's stories run (duality.mk) and the editor's Story panel compile with it.
//
// The engine gives every story its item and flag functions (nodes/dialogue/story_functions.h). ink needs
// a function the game supplies declared (`EXTERNAL give_item(item, count)`), so the build declares them: the
// whole folder is copied to the build's own, and each story's copy gets the declarations it lacks
// at its end. The end, so every line keeps its number in inklecate's messages; the whole folder,
// because inklecate looks for every INCLUDE beside the story it compiles.
//
// It also checks the items and flags ink names: each call written with a literal name
// (`give_item("potion", 1)`, `set_flag("boss_beaten", 1)`) must name a row of data/items.json or
// data/flags.json. A name ink builds at run time is checked when it runs.

#pragma once

#include <set>
#include <string>
#include <vector>

// One problem, worded as inklecate words its own: `ERROR: 'parts/shop.ink' line 4: ...`, the file
// relative to dialogue/ (so the editor's Problems panel reads both alike).
struct StorySourceProblem
{
    std::string file;
    int line = 0;
    std::string message;

    std::string text() const;
};

// A call to an engine function with a literal row id, found in a story's text.
struct InkTableCall
{
    int line = 0; // from 1
    std::string function, id;
    std::string table; // the table `id` must be a row of ("items", "flags")
};

// The engine functions' names, in the order the build declares them.
const std::vector<std::string> &engineFunctionNames();

// The files an ink text INCLUDEs, as written (relative to dialogue/).
std::vector<std::string> inkIncludes(const std::string &text);
// The functions an ink text declares EXTERNAL.
std::set<std::string> inkExternals(const std::string &text);
// Calls to the engine functions whose row id is a literal string; comments are skipped.
std::vector<InkTableCall> inkTableCalls(const std::string &text);
// The story's text with a declaration added at its end for each engine function not in `declared`.
// Lines already there keep their numbers.
std::string withEngineExternals(const std::string &text, const std::set<std::string> &declared);

// Copies every .ink file in `dialogueDir` (subfolders too) to `outDir`, emptied first, adding the
// declarations to each story (a .ink directly in the folder) that its text and its INCLUDEs lack.
// Checks the literal item and flag names in every file against `dataDir`'s items.json and flags.json
// (a missing file lists none). Paths are UTF-8. Returns the problems; the copies are written either way.
std::vector<StorySourceProblem> prepareStorySources(const std::string &dialogueDir, const std::string &outDir,
                                                    const std::string &dataDir);
