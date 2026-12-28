// ProjectSettingsWindow: the game's settings, as Godot's Project Settings (docs/editor-plan.md,
// section 4.7), in three tabs:
//
//   General           project.json: the ROM's name, the DS menu's title, subtitle and author,
//                     the start scene, the icon
//   Collision layers  project.json: names for layer bits 1 to 32 (the inspector's layer
//                     fields show them)
//   Input map         input.json: each action and its DS buttons; the built-in ui_* actions
//                     with their default buttons, rebound by changing them; the stylus
//                     gesture thresholds
//   Data              data/*.json: the game's tables, the item kinds among them (data_tables_tab.h)
//
// Changes are saved as they are made, as Godot does: a text field when it is left (or on
// Enter), a button at once. A value the build would refuse isn't saved; its problem shows
// under the fields until it is fixed. The files are read when the window opens; a file
// that doesn't read (edited by hand, with a mistake) is shown with its problem and not
// written over. Comments before a file's opening brace are kept.

#pragma once

#include "duality/asset_pipeline/project/engine_limits_table.h"
#include "duality/asset_pipeline/project/input_map_file.h"
#include "duality/asset_pipeline/project/project_file.h"
#include "editor/panels/data_tables_tab.h"
#include "editor/output_log/output_log.h"

#include <map>
#include <string>
#include <vector>

class ProjectSettingsWindow
{
public:
    // Read the project's project.json and input.json and show the window.
    void open(const std::string &projectFolder);
    bool isOpen() const { return open_; }

    // Draws it while open. True when project.json was written (the editor reads it again).
    // `sceneNames`: the start scene's choices; `singleScenes`: the one-screen scenes, the
    // choices for a second start scene on the other screen.
    bool draw(const std::vector<std::string> &sceneNames, const std::vector<std::string> &singleScenes, OutputLog &log);

private:
    bool drawGeneral(const std::vector<std::string> &sceneNames, const std::vector<std::string> &singleScenes,
                     OutputLog &log);
    // A tab of 32 names (collision layers, mesh layers), under what they are for.
    bool drawLayerNames(std::vector<std::string> &names, const char *help, OutputLog &log);
    bool drawScreenPlan(OutputLog &log);
    void drawInputMap(OutputLog &log);
    bool drawEngineLimits(OutputLog &log);
    bool drawLimitRow(const EngineLimit &limit); // true: changed and allowed
    // A button per DS button for an action, lit if bound; true when one was clicked.
    bool drawButtonToggles(std::vector<std::string> &buttons, bool canEmpty);
    bool drawGestureSettings(); // the stylus gesture thresholds; true if one changed
    bool saveProject(OutputLog &log);
    void saveInput(OutputLog &log);

    bool open_ = false;
    std::string folder_;

    ProjectFile project_;      // as edited
    ProjectFile savedProject_; // as on disk
    std::string projectError_; // project.json didn't read: shown, not edited

    InputMapFile input_;
    std::string inputError_;   // input.json didn't read: shown, not edited
    std::string newAction_;
    std::string actionProblem_; // the last rename or add that was refused
    std::vector<std::string> actionNames_; // the name fields' text, by action index
    std::map<std::string, int> limitDrafts_; // the limit fields' values while typed in, by key
    DataTablesTab data_; // data/*.json
    std::string limitProblem_;               // the last value refused
};
