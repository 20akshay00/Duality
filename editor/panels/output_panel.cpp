#include "editor/panels/output_panel.h"

#include "editor/panels/panel_focus.h"

void OutputPanel::draw(OutputLog &log)
{
    ImGui::Begin("Output");
    if (ImGui::SmallButton("Clear"))
        log.clear();
    ImGui::Separator();
    ImGui::BeginChild("lines", {0, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    const bool atBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1;
    for (const LogLine &line : log.lines())
    {
        const ImU32 colour = line.level == LogLevel::Error     ? monitor_style::ERR
                             : line.level == LogLevel::Warning ? monitor_style::WARN
                                                               : monitor_style::INK;
        ImGui::PushStyleColor(ImGuiCol_Text, colour);
        ImGui::TextUnformatted(line.text.c_str());
        ImGui::PopStyleColor();
    }
    if (log.lines().size() != linesSeen_ && atBottom)
        ImGui::SetScrollHereY(1.0f); // follow new lines
    linesSeen_ = log.lines().size();
    ImGui::EndChild();
    outlineFocusedPanel();
    ImGui::End();
}
