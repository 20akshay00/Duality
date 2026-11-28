#include "editor/document/set_scene_settings_command.h"

void SetSceneSettingsCommand::apply(SceneFile &file)
{
    before_ = file.settings;
    OrderedJson settings = OrderedJson::object();
    if (settings_.layout == SceneLayout::Single) // Dual is the default: no keys
    {
        settings["layout"] = "Single";
        settings["screen"] = settings_.screen == Screen::Bottom ? "Bottom" : "Top";
    }
    if (file.settings.contains("screenPlan")) // its own plan stays (SetScreenPlanCommand's)
        settings["screenPlan"] = file.settings["screenPlan"];
    file.settings = settings;
}

SceneSettings SetSceneSettingsCommand::read(const SceneFile &file)
{
    SceneSettings s;
    const OrderedJson &j = file.settings;
    if (j.contains("layout") && j["layout"] == "Single")
        s.layout = SceneLayout::Single;
    if (j.contains("screen") && j["screen"] == "Bottom")
        s.screen = Screen::Bottom;
    return s;
}
