// SetScreenPlanCommand: give a scene file a screen plan of its own ("screenPlan",
// platform/screen_plan.h), or take it away (the project's then). The canvas toolbar's
// Plan popup makes it.

#pragma once

#include "editor/document/undo/scene_command.h"

#include "duality/asset_pipeline/project/screen_plan_file.h"

#include <optional>

class SetScreenPlanCommand : public SceneCommand
{
public:
    explicit SetScreenPlanCommand(std::optional<ScreenPlanSpec> plan) : plan_(std::move(plan)) {}

    void apply(SceneFile &file) override;
    void revert(SceneFile &file) override { file.settings = before_; }
    std::string label() const override { return plan_ ? "Set screen plan" : "Use the project's screen plan"; }

    // The scene's own plan, if it has one (and it's valid).
    static std::optional<ScreenPlanSpec> read(const SceneFile &file);

private:
    std::optional<ScreenPlanSpec> plan_;
    OrderedJson before_;
};
