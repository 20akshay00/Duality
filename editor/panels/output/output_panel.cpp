#include "editor/panels/output/output_panel.h"

#include "editor/output_log/log_highlight.h"
#include "editor/widgets/panel_focus.h"

#include <cstdio>

namespace {

ImU32 withAlpha(ImU32 colour, int alpha) { return (colour & 0x00FFFFFFu) | (ImU32(alpha) << 24); }

// The line's text, a span at a time in its part's colour (a warning or error: all in its own).
void drawLine(const LogLine &line)
{
    if (line.level != LogLevel::Info)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, line.level == LogLevel::Error ? monitor_style::ERR : monitor_style::WARN);
        ImGui::TextUnformatted(line.text.c_str());
        ImGui::PopStyleColor();
        return;
    }
    bool first = true;
    for (const LogSpan &s : highlightLogLine(line.text))
    {
        const ImU32 colour = s.part == LogPart::Prefix      ? monitor_style::TOP
                             : s.part == LogPart::BuildStep ? monitor_style::FAINT
                             : s.part == LogPart::Location  ? monitor_style::BOTTOM
                             : s.part == LogPart::Name      ? monitor_style::WARN
                                                            : monitor_style::INK;
        if (!first)
            ImGui::SameLine(0, 0);
        first = false;
        ImGui::PushStyleColor(ImGuiCol_Text, colour);
        ImGui::TextUnformatted(line.text.data() + s.begin, line.text.data() + s.end);
        ImGui::PopStyleColor();
    }
    if (first)
        ImGui::TextUnformatted("");
}

} // namespace

void OutputPanel::draw(OutputLog &log)
{
    ImGui::Begin("Output");
    if (ImGui::SmallButton("Clear"))
        log.clear();
    ImGui::Separator();
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX |
                                  ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoPadOuterX;
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, {ImGui::GetStyle().CellPadding.x, std::round(2 * ImGui::GetStyle().FontScaleDpi)});
    if (ImGui::BeginTable("lines", 2, flags))
    {
        ImGui::TableSetupColumn("time", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("text", ImGuiTableColumnFlags_WidthFixed);
        const bool atBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1;
        const std::vector<LogLine> &lines = log.lines();
        ImGuiListClipper clipper; // only the rows in view
        clipper.Begin(int(lines.size()));
        while (clipper.Step())
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++)
            {
                const LogLine &line = lines[size_t(i)];
                ImGui::TableNextRow();
                if (line.level != LogLevel::Info)
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1,
                                           withAlpha(line.level == LogLevel::Error ? monitor_style::ERR : monitor_style::WARN, 28));
                ImGui::TableNextColumn();
                if (line.secondsOfDay >= 0)
                {
                    const int t = line.secondsOfDay;
                    char time[16];
                    std::snprintf(time, sizeof time, "%02d:%02d:%02d", t / 3600, t / 60 % 60, t % 60);
                    ImGui::PushStyleColor(ImGuiCol_Text, monitor_style::FAINT);
                    ImGui::TextUnformatted(time);
                    ImGui::PopStyleColor();
                }
                ImGui::TableNextColumn();
                drawLine(line);
            }
        if (lines.size() != linesSeen_ && atBottom)
            ImGui::SetScrollHereY(1.0f); // follow new lines
        linesSeen_ = lines.size();
        ImGui::EndTable();
    }
    ImGui::PopStyleVar();
    outlineFocusedPanel();
    ImGui::End();
}
