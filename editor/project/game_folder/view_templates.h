// View templates: the scenes, scripts and art duality ships for a game to copy in and restyle, such
// as the dialogue box and the speech bubble (templates/dialogue/, docs/dialogue-plan.md, D4) or the
// inventory (templates/items/, F10c). Each folder under templates/ with a template.json is one
// submenu of the editor's Templates menu: the file names the submenu and lists its views and each
// view's files, as paths that are the same in the template folder and in the game. Plain C++, tested
// (tests/editor/project/test_view_templates.cpp).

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

struct ViewTemplateFolder
{
    std::string folder; // where its files are: templates/dialogue
    std::string menu;   // its submenu's title, template.json's "menu": "Dialogue"
    std::vector<ViewTemplate> views;
};

// `templateFolder`/template.json; no views and `error` set if it can't be read, or if a view lists a
// file the folder lacks or a path that leaves the folder.
ViewTemplateFolder readViewTemplateFolder(const std::string &templateFolder, std::string &error);

// Every folder in `templatesRoot` that has a template.json, sorted by menu title. A folder that can't
// be read is left out and its error added to `errors`.
std::vector<ViewTemplateFolder> readViewTemplateFolders(const std::string &templatesRoot,
                                                        std::vector<std::string> &errors);

struct ViewTemplateCopy
{
    std::vector<std::string> copied;  // game paths written
    std::vector<std::string> kept;    // game paths that existed: left as they are, never overwritten
    std::vector<std::string> errors;
};

// Copies `view`'s files from `templateFolder` into `projectFolder`, making folders as needed.
ViewTemplateCopy copyViewTemplate(const ViewTemplate &view, const std::string &templateFolder,
                                  const std::string &projectFolder);
