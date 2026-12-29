// StoryCompiler: the story open in the Story panel compiled as the game's build compiles it
// (docs/dialogue-plan.md, D5): inklecate (ink's compiler) turns dialogue/NAME.ink into JSON, and
// dlstory bakes its markup and writes the binary the engine plays. The editor's copies go to
// build/editor/dialogue/, apart from the game build's, so a build running meanwhile isn't disturbed.
//
// First the folder goes through the build's story sources (asset_pipeline/stories/story_sources.h):
// copied to build/editor/dialogue/source/ with the item functions declared, item names checked.
//
// It watches the game's dialogue/ folder and data/items.json: a moment after any .ink file there is
// saved (the story or a part it INCLUDEs), or data/items.json, the story compiles again. One run at a time, on a thread of its own; a save
// during a run starts another when it ends.
//
// inklecate is the engine's toolchain/inklecate/; dlstory is built with the editor
// (build/tools/ in the engine's folder).

#pragma once

#include "editor/project/builds/build_problems.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

struct StoryCompileResult
{
    std::string story;  // its name ("talk")
    bool ok = false;
    std::string output; // what inklecate and dlstory wrote, for the Output panel
    std::vector<BuildProblem> problems;
    std::string jsonPath, binPath; // whole paths, written when ok
};

class StoryCompiler
{
public:
    ~StoryCompiler(); // waits for a run in progress

    // Compiles dialogue/`story`.ink of the game in `gameFolder` now, and again after each save in
    // its dialogue/ folder. "" for the story stops it. Folders are UTF-8 with '/' separators.
    void follow(const std::string &engineFolder, const std::string &gameFolder, const std::string &story);
    // Called every frame: a run that finished since the last call.
    std::optional<StoryCompileResult> poll();

private:
    bool scan(); // true if a .ink file changed since the last scan
    void start();
    void join();

    std::string engine_, game_, story_;
    std::map<std::string, std::filesystem::file_time_type> stamps_;
    std::chrono::steady_clock::time_point scannedAt_{}, changedAt_{};
    bool pending_ = false, running_ = false;
    std::thread worker_;
    std::atomic<bool> finished_{true};
    std::mutex resultMutex_;
    StoryCompileResult result_;
};
