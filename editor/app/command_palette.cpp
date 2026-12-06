#include "editor/app/command_palette.h"

#include "duality/pc_tools/monitor/monitor_style.h"
#include "editor/widgets/list_keys.h"
#include "editor/widgets/text_input.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <vector>

namespace {

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

// Every word of the filter appears in the label or the id.
bool matches(const AppCommand &c, const std::string &filter)
{
    const std::string haystack = lower(c.label + " " + c.id);
    std::istringstream words(lower(filter));
    std::string word;
    while (words >> word)
        if (haystack.find(word) == std::string::npos)
            return false;
    return true;
}

} // namespace

void CommandPalette::draw(const AppCommandList &commands)
{
    const char *POPUP = "Command palette";
    if (chosen_)
    {
        const AppCommand *c = chosen_;
        chosen_ = nullptr;
        if (c->isEnabled())
            c->run();
    }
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
    ImGui::SetNextWindowSize({std::min(ImGui::GetFontSize() * 49, vp->WorkSize.x * 0.8f), 0});
    if (!ImGui::BeginPopupModal(POPUP, nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                                                    ImGuiWindowFlags_AlwaysAutoResize))
        return;
    claimListKeys();

    std::vector<const AppCommand *> shown;
    for (const AppCommand &c : commands.all())
        if (matches(c, filter_))
            shown.push_back(&c);
    highlighted_ = shown.empty() ? 0 : std::clamp(highlighted_, 0, int(shown.size()) - 1);

    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    if (textInput("##filter", filter_, ImGuiInputTextFlags_AutoSelectAll, "Type a command"))
        highlighted_ = 0;
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) && !shown.empty())
        highlighted_ = (highlighted_ + 1) % int(shown.size());
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) && !shown.empty())
        highlighted_ = (highlighted_ + int(shown.size()) - 1) % int(shown.size());

    const AppCommand *chosen = nullptr;
    if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter))
        chosen = shown.empty() ? nullptr : shown[size_t(highlighted_)];

    ImGui::BeginChild("commands", {0, std::min(12, int(shown.size())) * ImGui::GetTextLineHeightWithSpacing() + 8});
    for (int i = 0; i < int(shown.size()); i++)
    {
        const AppCommand &c = *shown[size_t(i)];
        ImGui::BeginDisabled(!c.isEnabled());
        if (ImGui::Selectable(c.label.c_str(), i == highlighted_))
            chosen = &c;
        if (i == highlighted_)
            ImGui::SetScrollHereY();
        const std::string keys = AppCommandList::shortcutText(c.shortcut);
        if (!keys.empty())
        {
            ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - ImGui::CalcTextSize(keys.c_str()).x);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED), "%s", keys.c_str());
        }
        ImGui::EndDisabled();
    }
    if (shown.empty())
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED), "No command matches");
    ImGui::EndChild();

    if (ImGui::IsKeyPressed(ImGuiKey_Escape))
        ImGui::CloseCurrentPopup();
    if (chosen && chosen->isEnabled())
    {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        chosen_ = chosen;
        return;
    }
    ImGui::EndPopup();
}
