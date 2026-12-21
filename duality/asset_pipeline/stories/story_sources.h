// Story sources: a game's dialogue/ folder made ready for inklecate (docs/game-features-plan.md, F10b).
// PC only: dlscene's stories run (duality.mk) and the editor's Story panel compile with it.
//
// The engine gives every story four item functions (nodes/dialogue/story_item_functions.h). ink needs a function
// the game supplies declared (`EXTERNAL give_item(item, count)`), so the build declares them: the
// whole folder is copied to the build's own, and each story's copy gets the declarations it lacks
// at its end. The end, so every line keeps its number in inklecate's messages; the whole folder,
// because inklecate looks for every INCLUDE beside the story it compiles.
//
// It also checks the items ink names: each call written with a literal name (`give_item("potion",
// 1)`) must name an item in data/items.json. A name ink builds at run time is checked when it runs.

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

// A call to an item function with a literal item name, found in a story's text.
struct InkItemCall
{
    int line = 0; // from 1
    std::string function, item;
};

// The item functions' declarations, in the order the build adds them.
const std::vector<std::string> &itemFunctionNames();

// The files an ink text INCLUDEs, as written (relative to dialogue/).
std::vector<std::string> inkIncludes(const std::string &text);
// The functions an ink text declares EXTERNAL.
std::set<std::string> inkExternals(const std::string &text);
// Calls to the item functions whose item is a literal string; comments are skipped.
std::vector<InkItemCall> inkItemCalls(const std::string &text);
// The story's text with a declaration added at its end for each item function not in `declared`.
// Lines already there keep their numbers.
std::string withItemExternals(const std::string &text, const std::set<std::string> &declared);

// Copies every .ink file in `dialogueDir` (subfolders too) to `outDir`, emptied first, adding the
// declarations to each story (a .ink directly in the folder) that its text and its INCLUDEs lack.
// Checks the literal item names in every file against `itemsPath` (data/items.json; a missing file lists
// no items). Paths are UTF-8. Returns the problems; the copies are written either way.
std::vector<StorySourceProblem> prepareStorySources(const std::string &dialogueDir, const std::string &outDir,
                                                    const std::string &itemsPath);
