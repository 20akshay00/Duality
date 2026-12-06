// InstanceSceneDialog: pick a scene to place as an instance under the selected node
// (docs/editor-plan.md, section 5.2; Ctrl+Shift+A): the project's scenes and its maps
// (a map is a scene too). Typing filters, Up / Down move, Enter takes, Esc closes.
// A scene can't contain itself, so the open scene isn't offered.

#pragma once

#include <optional>
#include <string>
#include <vector>

class InstanceSceneDialog
{
public:
    void open() { opening_ = true; }
    // `scenes`, `maps`: the names to offer. Returns the one picked (the dialog has closed then).
    std::optional<std::string> draw(const std::vector<std::string> &scenes, const std::vector<std::string> &maps,
                                    const std::string &openScene);

private:
    bool opening_ = false;
    std::string filter_;
    int highlighted_ = 0;
};
