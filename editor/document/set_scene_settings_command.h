// SetSceneSettingsCommand: change a scene file's settings, its "layout" and "screen"
// (scene_data.h; nodes/tree/scene_stage.h): Dual (both screens, the default: no keys),
// or Single on the top or the bottom screen. The canvas toolbar's layout menu makes it.

#pragma once

#include "editor/document/scene_command.h"

#include "duality/nodes/io/scene_data.h"

class SetSceneSettingsCommand : public SceneCommand
{
public:
    explicit SetSceneSettingsCommand(SceneSettings settings) : settings_(settings) {}

    void apply(SceneFile &file) override;
    void revert(SceneFile &file) override { file.settings = before_; }
    std::string label() const override { return "Set scene layout"; }

    // A file's settings as the engine reads them (missing keys: the defaults).
    static SceneSettings read(const SceneFile &file);

private:
    SceneSettings settings_;
    OrderedJson before_;
};
