// EditorProject: the game folder the editor has open: its project.json (settings)
// and the scene files under scenes/. Files are the truth (docs/editor-plan.md,
// section 1): this reads them (and sets the start scene); nothing is cached between runs.

#pragma once

#include "duality/asset_pipeline/project/project_file.h"

#include <string>
#include <vector>

class EditorProject
{
public:
    // A game folder: one with a project.json. False, with a message, otherwise.
    bool open(const std::string &folder, std::string &error);
    bool isOpen() const { return !folder_.empty(); }

    const std::string &folder() const { return folder_; } // UTF-8, '/' separators
    const ProjectFile &settings() const { return settings_; }
    // Read project.json again (after Project Settings wrote it). False, with a message, if
    // it doesn't read; the settings then stay as they were.
    bool reloadSettings(std::string &error);
    // project.json's start scene set to `scene` (read again first, so other changes stay) and
    // written. False, with a message, if it doesn't read or can't be written.
    bool setStartScene(const std::string &scene, std::string &error);

    // scenes/*.scene.json, by name ("world"), sorted. Read again by rescan().
    const std::vector<std::string> &sceneNames() const { return scenes_; }
    std::string scenePath(const std::string &sceneName) const;
    // dialogue/*.ink directly in the folder (stories; subfolders hold parts they INCLUDE), by name
    // ("familiar"), sorted. Read again by rescan().
    const std::vector<std::string> &storyNames() const { return stories_; }
    void rescan();

private:
    std::string folder_;
    ProjectFile settings_;
    std::vector<std::string> scenes_;
    std::vector<std::string> stories_;
};
