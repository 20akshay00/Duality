// View templates: the scenes, scripts and art duality ships for a game to copy in and restyle, such
// as the dialogue box and the speech bubble (templates/dialogue/, docs/dialogue-plan.md, D4). A
// folder's template.json lists its views and each view's files, as paths that are the same in the
// template folder and in the game. Plain C++, tested (tests/editor/test_view_templates.cpp).

#pragma once

#include <string>
#include <vector>

struct ViewTemplate
{
    std::string name;        // "Dialogue box": the menu entry
    std::string description; // its tooltip
    std::string scene;       // the file the editor opens after copying, "scenes/dialogue_box.scene.json"
    std::vector<std::string> files;
};

// The views in `templateFolder`/template.json; an empty list and `error` set if it can't be read, or
// if a view lists a file the folder lacks or a path that leaves the folder.
std::vector<ViewTemplate> readViewTemplates(const std::string &templateFolder, std::string &error);

struct ViewTemplateCopy
{
    std::vector<std::string> copied;  // game paths written
    std::vector<std::string> kept;    // game paths that existed: left as they are, never overwritten
    std::vector<std::string> errors;
};

// Copies `view`'s files from `templateFolder` into `projectFolder`, making folders as needed.
ViewTemplateCopy copyViewTemplate(const ViewTemplate &view, const std::string &templateFolder,
                                  const std::string &projectFolder);
