// The language the canvas previews (docs/game-features-plan.md, F9): the Strings panel's table,
// unsaved edits included, built into the ROM's string files in memory (the build's own
// buildStringFiles) and handed to the preview's platform, so the engine's translation:: runs on it as
// in the game. Labels translate as they enter the tree: after a change the app rebuilds the preview.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct StringTable;

class PreviewLanguage
{
public:
    // The table (nullptr: the game has none, or it can't be read) at `revision`, shown in `code`
    // ("" or a code it lacks: its first language). true if what the preview shows changed: rebuild it.
    // Problems building the files go to `problems` (the preview then shows the keys).
    bool sync(const StringTable *table, uint32_t revision, const std::string &code, std::vector<std::string> &problems);
    // The language shown; "" without a table.
    const std::string &language() const { return language_; }

private:
    uint32_t revision_ = 0;
    std::string language_;
    bool hadTable_ = false;
};
