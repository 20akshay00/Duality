// SceneListPanel: the project's scenes (scenes/*.scene.json); a double-click or
// Enter opens one in a tab. The full Assets panel (art, sounds, maps, with
// previews) replaces it in step 3g.

#pragma once

#include "editor/project/editor_project.h"

#include <string>

class SceneListPanel
{
public:
    // The scene to open this frame, or "".
    std::string draw(const EditorProject &project, const std::string &activeScene);

private:
    std::string selected_;
};
