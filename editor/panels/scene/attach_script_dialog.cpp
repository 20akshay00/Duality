#include "editor/panels/scene/attach_script_dialog.h"

#include "editor/widgets/text_input.h"
#include "editor/project/node_types/script_template.h"
#include "duality/pc_tools/monitor/monitor_style.h"

#include "imgui.h"

#include <algorithm>

void AttachScriptDialog::open(AttachScriptChoice defaults)
{
    choice_ = std::move(defaults);
    opening_ = true;
}

std::optional<AttachScriptChoice>
AttachScriptDialog::draw(const std::function<std::string(const AttachScriptChoice &)> &problem)
{
    const char *POPUP = "Attach script";
    if (opening_)
    {
        ImGui::OpenPopup(POPUP);
        opening_ = false;
    }
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos({vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.15f},
                            ImGuiCond_Always, {0.5f, 0.0f});
    ImGui::SetNextWindowSize({std::min(ImGui::GetFontSize() * 40, vp->WorkSize.x * 0.8f), 0});
    if (!ImGui::BeginPopupModal(POPUP, nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize))
        return std::nullopt;

    const auto muted = ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED);
    ImGui::PushStyleColor(ImGuiCol_Text, muted);
    ImGui::TextWrapped("A C++ class derived from the base, registered with DL_TYPE.");
    ImGui::PopStyleColor();
    if (ImGui::BeginTable("fields", 2, ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("field", ImGuiTableColumnFlags_WidthStretch);
        auto field = [&](const char *label, const char *id, std::string &text, bool focus) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::TableNextColumn();
            if (focus && ImGui::IsWindowAppearing())
                ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(-1);
            textInput(id, text, ImGuiInputTextFlags_AutoSelectAll);
        };
        field("Class", "##class", choice_.className, true);
        field("Base", "##base", choice_.base, false);
        field("Folder", "##folder", choice_.folder, false);
        ImGui::EndTable();
    }

    const std::string why = problem(choice_);
    if (why.empty())
    {
        const std::string stem = scriptFileStem(choice_.className);
        std::string folder = choice_.folder;
        while (!folder.empty() && folder.back() == '/')
            folder.pop_back();
        ImGui::TextColored(muted, "Writes %s/%s.h and %s.cpp; the node becomes a %s.", folder.c_str(), stem.c_str(),
                           stem.c_str(), choice_.className.c_str());
    }
    else
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::ERR), "%s", why.c_str());

    const bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter);
    std::optional<AttachScriptChoice> chosen;
    ImGui::BeginDisabled(!why.empty());
    if (ImGui::Button("Create") || (why.empty() && enter))
        chosen = choice_;
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape) || chosen)
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return chosen;
}
