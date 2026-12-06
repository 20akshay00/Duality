#include "editor/document/value_edits/set_screen_plan_command.h"

void SetScreenPlanCommand::apply(SceneFile &file)
{
    before_ = file.settings;
    OrderedJson settings = OrderedJson::object(); // "layout", "screen", then the plan (canonical order)
    for (const char *key : {"layout", "screen"})
        if (file.settings.contains(key))
            settings[key] = file.settings[key];
    if (plan_)
        settings["screenPlan"] = screenPlanJson(*plan_);
    file.settings = settings;
}

std::optional<ScreenPlanSpec> SetScreenPlanCommand::read(const SceneFile &file)
{
    if (!file.settings.contains("screenPlan"))
        return std::nullopt;
    ScreenPlanSpec spec;
    std::string problem;
    if (!parseScreenPlan(file.settings["screenPlan"], spec, problem))
        return std::nullopt;
    return spec;
}
