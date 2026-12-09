#include "editor/canvas/source_tab/source_view.h"

#include "editor/canvas/source_tab/json_tokens.h"
#include "editor/widgets/editor_metrics.h"
#include "duality/pc_tools/monitor/monitor_style.h"

#include <cmath>
#include <vector>

namespace {

constexpr ImU32 LAVENDER = IM_COL32(0xb9, 0x9c, 0xff, 0xff);

ImU32 colourOf(JsonTokenKind kind)
{
    switch (kind)
    {
    case JsonTokenKind::Key:
        return monitor_style::BOTTOM;
    case JsonTokenKind::Number:
    case JsonTokenKind::Literal:
        return LAVENDER;
    case JsonTokenKind::Punctuation:
        return monitor_style::FAINT;
    case JsonTokenKind::Comment:
        return monitor_style::MUTED;
    default:
        return monitor_style::INK;
    }
}

} // namespace

void drawSource(const std::string &text, const std::string &path, ImFont *mono)
{
    std::vector<std::string> lines;
    for (size_t from = 0; from <= text.size();)
    {
        size_t end = text.find('\n', from);
        if (end == std::string::npos)
            end = text.size();
        if (end == text.size() && from == end && !lines.empty())
            break; // the newline at the end makes no extra line
        lines.push_back(text.substr(from, end - from));
        from = end + 1;
    }

    // A line above: what this is, and Copy.
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED), "%s  \xC2\xB7  %d lines, as Save writes it",
                       path.c_str(), int(lines.size()));
    ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize("Copy").x - ImGui::GetStyle().FramePadding.x * 2);
    if (ImGui::Button("Copy"))
        ImGui::SetClipboardText(text.c_str());

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(monitor_style::SUNK));
    ImGui::BeginChild("source", {0, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::PushFont(mono, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, editor_metrics::joined()});
    const int digits = int(std::to_string(lines.size()).size());
    const float gutter = ImGui::CalcTextSize("0").x * float(digits + 2);
    ImGuiListClipper clipper;
    clipper.Begin(int(lines.size()));
    while (clipper.Step())
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++)
        {
            const std::string &line = lines[size_t(i)];
            const std::string number = std::to_string(i + 1);
            const float x0 = ImGui::GetCursorPosX();
            ImGui::SetCursorPosX(x0 + gutter - ImGui::CalcTextSize("0").x * float(number.size() + 1));
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::FAINT), "%s", number.c_str());
            ImGui::SameLine(x0 + gutter + ImGui::CalcTextSize("0").x);
            bool first = true;
            for (const JsonToken &t : jsonTokens(line))
            {
                if (!first)
                    ImGui::SameLine(0, 0);
                first = false;
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(colourOf(t.kind)));
                ImGui::TextUnformatted(line.data() + t.begin, line.data() + t.end);
                ImGui::PopStyleColor();
            }
            if (first)
                ImGui::NewLine();
        }
    ImGui::PopStyleVar();
    ImGui::PopFont();
    ImGui::EndChild();
    ImGui::PopStyleColor();
}
