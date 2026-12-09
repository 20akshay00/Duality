#include "editor/widgets/toolbar_tooltip.h"

#include "editor/widgets/toolbar_help.h"

#include <string>

namespace {

// Like ImGui's own hovered item: what the mouse was over, kept for one frame.
const char *hoveredId = nullptr;
int hoveredFrame = -2;

} // namespace

void toolbarTooltip(const char *helpId, ImGuiHoveredFlags delay)
{
    if (!ImGui::IsItemHovered())
        return;
    hoveredId = helpId;
    hoveredFrame = ImGui::GetFrameCount();
    const ToolbarHelpEntry *e = findToolbarHelp(helpId);
    if (!e || !ImGui::IsItemHovered(delay))
        return;
    ImGui::BeginTooltip();
    ImGui::TextUnformatted(toolbarTipTitle(*e).c_str());
    if (hasMoreHelp(*e))
    {
        ImGui::SameLine();
        ImGui::TextDisabled("F1: more");
    }
    const std::string_view sentence = firstSentence(e->text);
    ImGui::TextUnformatted(sentence.data(), sentence.data() + sentence.size());
    ImGui::EndTooltip();
}

const char *hoveredToolbarHelp() { return hoveredFrame >= ImGui::GetFrameCount() - 1 ? hoveredId : nullptr; }
