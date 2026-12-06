#include "editor/panels/output/problems_panel.h"

#include "editor/widgets/editor_tooltip.h"
#include "editor/widgets/panel_focus.h"
#include "duality/pc_tools/monitor/monitor_style.h"

#include "imgui.h"

namespace {

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

std::string location(const BuildProblem &p)
{
    std::string at = p.file;
    if (p.line > 0)
        at += ":" + std::to_string(p.line);
    return at;
}

} // namespace

void ProblemsPanel::set(const std::string &source, std::vector<BuildProblem> problems)
{
    for (auto &s : sources_)
        if (s.first == source)
        {
            s.second = std::move(problems);
            return;
        }
    sources_.push_back({source, std::move(problems)});
}

int ProblemsPanel::errorCount() const
{
    int n = 0;
    for (const auto &s : sources_)
        for (const BuildProblem &p : s.second)
            n += p.error ? 1 : 0;
    return n;
}

int ProblemsPanel::count() const
{
    int n = 0;
    for (const auto &s : sources_)
        n += int(s.second.size());
    return n;
}

std::optional<BuildProblem> ProblemsPanel::draw()
{
    std::optional<BuildProblem> clicked;
    const int n = count();
    const std::string title = (n ? "Problems (" + std::to_string(n) + ")" : std::string("Problems")) + WINDOW_ID;
    ImGui::Begin(title.c_str());
    if (n == 0)
        ImGui::TextDisabled("No problems in the last builds.");
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit;
    if (n > 0 && ImGui::BeginTable("##problems", 3, flags))
    {
        ImGui::TableSetupColumn("##kind", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("##message", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("##where", ImGuiTableColumnFlags_WidthFixed);
        int id = 0;
        for (const auto &[source, problems] : sources_)
            for (const BuildProblem &p : problems)
            {
                ImGui::PushID(id++);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextColored(colour(p.error ? monitor_style::ERR : monitor_style::WARN), p.error ? "error" : "warning");
                ImGui::SameLine();
                // The whole row is the click target.
                if (ImGui::Selectable("##row", false, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap) &&
                    !p.file.empty())
                    clicked = p;
                auto problemText = [](const BuildProblem &q, const std::string &from) {
                    return std::string(q.error ? "error: " : "warning: ") + q.message + "  " + location(q) + "  " + from;
                };
                if (ImGui::BeginPopupContextItem("##copy")) // right-click: copy it, or every problem
                {
                    if (ImGui::MenuItem("Copy problem"))
                        ImGui::SetClipboardText(problemText(p, source).c_str());
                    if (ImGui::MenuItem("Copy all"))
                    {
                        std::string all;
                        for (const auto &[from, list] : sources_)
                            for (const BuildProblem &q : list)
                                all += problemText(q, from) + "\n";
                        ImGui::SetClipboardText(all.c_str());
                    }
                    ImGui::EndPopup();
                }
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                    editor_tooltip::text("%s\n%s%s", p.message.c_str(), location(p).c_str(),
                                         p.file.empty() ? "" : "\nClick to open it there.");
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(p.message.c_str());
                ImGui::TableNextColumn();
                ImGui::TextColored(colour(monitor_style::MUTED), "%s  %s", location(p).c_str(), source.c_str());
                ImGui::PopID();
            }
        ImGui::EndTable();
    }
    outlineFocusedPanel();
    ImGui::End();
    return clicked;
}
