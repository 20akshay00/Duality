// ProjectWatcher: files of the game changed outside the editor (docs/editor-plan.md, v1
// "file watching"): a scene saved by hand or by git, art saved from Aseprite, a map from
// Tiled, project.json from a text editor. It compares the files' times every second:
//
//   scenes/*.scene.json        each changed scene, by path (the app reloads its tab if it
//                              has no unsaved changes, and rebuilds the preview: an
//                              instanced scene may have changed)
//   art/ maps/ fonts/ sounds/  "assets changed" (the app converts them again)
//   models/ materials/
//   project.json               "settings changed"
//
// Source files are the registry refresh's (registry_refresh.h). The editor marks its own
// writes seen (markSeen: a scene's save, a moved file, a chip sound's edit), or each would
// cost a reload a second later: a scene's, the preview's, or every asset's conversion. A
// write it doesn't mark still shows up; the app compares a scene's text before reloading it.
//
// Plain C++ (no SDL, no ImGui), tested in tests/editor/project/.

#pragma once

#include <chrono>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

struct ProjectChanges
{
    std::vector<std::string> scenes; // whole paths (UTF-8, '/'), changed, added or removed
    bool assets = false;
    bool settings = false;
    bool strings = false; // strings.csv
    bool any() const { return !scenes.empty() || assets || settings || strings; }
};

class ProjectWatcher
{
public:
    // Watch this game folder ("" stops); the files as they are now count as seen.
    void watch(const std::string &projectFolder);
    // Called every frame: scans once a second.
    ProjectChanges poll();
    // Scans now (tests).
    ProjectChanges scan();
    // These files (whole paths) count as seen as they are now: the editor wrote or moved them itself.
    void markSeen(const std::vector<std::string> &paths);

private:
    using Stamps = std::map<std::string, std::filesystem::file_time_type>;
    Stamps read() const;

    std::string folder_;
    Stamps stamps_;
    std::chrono::steady_clock::time_point lastScan_{};
};
