#include "editor/widgets/asset_load_notice.h"

#include "editor/widgets/editor_metrics.h"

#include "imgui.h"

#include <algorithm>
#include <string>

using namespace editor_metrics;

namespace {

std::string countText(const AssetLoadProgress::Snapshot &p)
{
    if (p.total == 0)
        return "Finding the game's assets";
    return "Converting the game's assets: " + std::to_string(std::min(p.done + 1, p.total)) + " of " +
           std::to_string(p.total);
}

} // namespace

void drawAssetLoadNotice(const AssetLoadProgress::Snapshot &progress)
{
    const std::string count = countText(progress);
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float width = std::min(avail.x, scaled(360));
    const float height = ImGui::GetTextLineHeightWithSpacing() * 3 + betweenGroups();
    const ImVec2 start = ImGui::GetCursorPos();
    ImGui::SetCursorPos({start.x + std::max(0.0f, (avail.x - width) / 2), start.y + std::max(0.0f, (avail.y - height) / 2)});
    ImGui::BeginGroup();
    ImGui::TextUnformatted(count.c_str());
    ImGui::TextDisabled("%s", progress.file.empty() ? " " : progress.file.c_str());
    ImGui::Dummy({0, inGroup()});
    const float fraction = progress.total > 0 ? float(progress.done) / float(progress.total) : 0.0f;
    ImGui::ProgressBar(fraction, {width, 0}, "");
    ImGui::EndGroup();
}

void drawAssetLoadLine(const AssetLoadProgress::Snapshot &progress)
{
    const std::string text = countText(progress) + (progress.file.empty() ? "" : " (" + progress.file + ")");
    const ImVec2 at = ImGui::GetWindowContentRegionMin();
    const ImVec2 origin = ImGui::GetWindowPos();
    const ImVec2 pos{origin.x + at.x + inGroup(), origin.y + at.y + inGroup()};
    ImDrawList *draw = ImGui::GetWindowDrawList();
    const ImVec2 size = ImGui::CalcTextSize(text.c_str());
    const ImVec2 pad{inGroup(), joined()};
    draw->AddRectFilled({pos.x - pad.x, pos.y - pad.y}, {pos.x + size.x + pad.x, pos.y + size.y + pad.y},
                        ImGui::GetColorU32(ImGuiCol_PopupBg));
    draw->AddText(pos, ImGui::GetColorU32(ImGuiCol_Text), text.c_str());
}
