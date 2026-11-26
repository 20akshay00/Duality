#include "editor/panels/scene_list_panel.h"

#include "editor/panels/panel_focus.h"

std::string SceneListPanel::draw(const EditorProject &project, const std::string &activeScene)
{
    std::string open;
    ImGui::Begin("Scenes");
    if (!project.isOpen())
        ImGui::TextDisabled("No project open (File > Open Project).");
    else if (project.sceneNames().empty())
        ImGui::TextDisabled("No scenes in %s/scenes.", project.folder().c_str());
    for (const std::string &name : project.sceneNames())
    {
        const bool isStart = name == project.settings().startScene;
        if (ImGui::Selectable(name.c_str(), selected_ == name || (selected_.empty() && name == activeScene),
                              ImGuiSelectableFlags_AllowDoubleClick))
        {
            selected_ = name;
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                open = name;
        }
        if (isStart)
        {
            ImGui::SameLine();
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED), "start");
        }
    }
    // Panel key: Enter opens the selected scene (only while this panel has focus).
    if (!selected_.empty() && (ImGui::Shortcut(ImGuiKey_Enter) || ImGui::Shortcut(ImGuiKey_KeypadEnter)))
        open = selected_;
    outlineFocusedPanel();
    ImGui::End();
    return open;
}
