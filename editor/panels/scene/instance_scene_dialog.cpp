#include "editor/panels/scene/instance_scene_dialog.h"

#include "editor/widgets/text_input.h"
#include "duality/pc_tools/monitor/monitor_style.h"

#include "imgui.h"
#include "editor/widgets/list_keys.h"

#include <algorithm>
#include <cctype>

namespace {

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

} // namespace

std::optional<std::string> InstanceSceneDialog::draw(const std::vector<std::string> &scenes,
                                                     const std::vector<std::string> &maps, const std::string &openScene)
{
    const char *POPUP = "Instance a scene";
    if (opening_)
    {
        filter_.clear();
        highlighted_ = 0;
        ImGui::OpenPopup(POPUP);
        opening_ = false;
    }
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos({vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.15f},
                            ImGuiCond_Always, {0.5f, 0.0f});
    ImGui::SetNextWindowSize({std::min(ImGui::GetFontSize() * 40, vp->WorkSize.x * 0.8f), 0});
    if (!ImGui::BeginPopupModal(POPUP, nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize))
        return std::nullopt;
    claimListKeys();

    struct Entry
    {
        std::string name;
        bool map;
    };
    std::vector<Entry> shown;
    for (const std::string &s : scenes)
        if (s != openScene && lower(s).find(lower(filter_)) != std::string::npos)
            shown.push_back({s, false});
    for (const std::string &m : maps)
        if (m != openScene && lower(m).find(lower(filter_)) != std::string::npos)
            shown.push_back({m, true});
    highlighted_ = shown.empty() ? 0 : std::clamp(highlighted_, 0, int(shown.size()) - 1);

    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    if (textInput("##filter", filter_, ImGuiInputTextFlags_AutoSelectAll, "Search scenes and maps"))
        highlighted_ = 0;
    if (!shown.empty() && ImGui::IsKeyPressed(ImGuiKey_DownArrow))
        highlighted_ = (highlighted_ + 1) % int(shown.size());
    if (!shown.empty() && ImGui::IsKeyPressed(ImGuiKey_UpArrow))
        highlighted_ = (highlighted_ + int(shown.size()) - 1) % int(shown.size());
    std::optional<std::string> chosen;
    if (!shown.empty() && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)))
        chosen = shown[size_t(highlighted_)].name;

    ImGui::BeginChild("scenes", {0, std::min(12, std::max(1, int(shown.size()))) * ImGui::GetTextLineHeightWithSpacing() + 8});
    for (int i = 0; i < int(shown.size()); i++)
    {
        ImGui::PushID(i);
        if (ImGui::Selectable(shown[size_t(i)].name.c_str(), i == highlighted_, ImGuiSelectableFlags_AllowDoubleClick))
        {
            highlighted_ = i;
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                chosen = shown[size_t(i)].name;
        }
        if (shown[size_t(i)].map)
        {
            ImGui::SameLine();
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED), "map");
        }
        ImGui::PopID();
    }
    if (shown.empty())
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED), "No scene matches");
    ImGui::EndChild();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape) || chosen)
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return chosen;
}
