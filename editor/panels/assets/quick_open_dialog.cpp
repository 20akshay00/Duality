#include "editor/panels/assets/quick_open_dialog.h"

#include "editor/widgets/editor_icons.h"
#include "editor/widgets/list_keys.h"
#include "editor/widgets/text_input.h"
#include "duality/pc_tools/monitor/monitor_style.h"

#include "imgui.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace {

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

bool matches(const QuickOpenEntry &e, const std::string &filter)
{
    const std::string haystack = lower(e.name + " " + e.path);
    std::istringstream words(lower(filter));
    std::string word;
    while (words >> word)
        if (haystack.find(word) == std::string::npos)
            return false;
    return true;
}

} // namespace

void QuickOpenDialog::open(std::vector<QuickOpenEntry> entries)
{
    entries_ = std::move(entries);
    opening_ = true;
}

std::optional<QuickOpenEntry> QuickOpenDialog::draw()
{
    const char *POPUP = "Quick open";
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
    if (!ImGui::BeginPopupModal(POPUP, nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                                                    ImGuiWindowFlags_AlwaysAutoResize))
        return std::nullopt;
    claimListKeys();

    std::vector<const QuickOpenEntry *> shown;
    for (const QuickOpenEntry &e : entries_)
        if (matches(e, filter_))
            shown.push_back(&e);
    highlighted_ = shown.empty() ? 0 : std::clamp(highlighted_, 0, int(shown.size()) - 1);

    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    if (textInput("##filter", filter_, ImGuiInputTextFlags_AutoSelectAll, "Open a scene or a source file"))
        highlighted_ = 0;
    if (!shown.empty() && ImGui::IsKeyPressed(ImGuiKey_DownArrow))
        highlighted_ = (highlighted_ + 1) % int(shown.size());
    if (!shown.empty() && ImGui::IsKeyPressed(ImGuiKey_UpArrow))
        highlighted_ = (highlighted_ + int(shown.size()) - 1) % int(shown.size());
    std::optional<QuickOpenEntry> chosen;
    if (!shown.empty() && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)))
        chosen = *shown[size_t(highlighted_)];

    const float row = std::max(ImGui::GetTextLineHeightWithSpacing(), iconSize() + 4);
    ImGui::BeginChild("entries", {0, std::min(14, std::max(1, int(shown.size()))) * row + 8});
    for (int i = 0; i < int(shown.size()); i++)
    {
        const QuickOpenEntry &e = *shown[size_t(i)];
        ImGui::PushID(i);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable("##e", i == highlighted_, ImGuiSelectableFlags_AllowDoubleClick, {0, row}))
        {
            highlighted_ = i;
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                chosen = e;
        }
        if (i == highlighted_)
            ImGui::SetScrollHereY();
        ImDrawList *draw = ImGui::GetWindowDrawList();
        const float s = iconSize();
        drawIcon(draw, {at.x + 4, at.y + (row - s) / 2}, editorIcons().ui(e.script ? "script" : "instance"),
                 e.script ? monitor_style::BOTTOM : monitor_style::MUTED);
        const float textY = at.y + (row - ImGui::GetFontSize()) / 2;
        draw->AddText({at.x + s + 14, textY}, monitor_style::INK, e.name.c_str());
        const float nameW = ImGui::CalcTextSize(e.name.c_str()).x;
        draw->AddText({at.x + s + 14 + nameW + 12, textY}, monitor_style::FAINT, e.path.c_str());
        ImGui::PopID();
    }
    if (shown.empty())
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED), "Nothing matches");
    ImGui::EndChild();
    if (ImGui::IsKeyPressed(ImGuiKey_Escape) || chosen)
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return chosen;
}
