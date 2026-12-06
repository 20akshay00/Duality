// See dsi_panel.h.

#include "editor/panels/output/dsi_panel.h"

#include "duality/pc_tools/monitor/monitor_style.h"
#include "editor/widgets/editor_tooltip.h"
#include "imgui.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float FRAME_MS = 1000.0f / 59.8261f; // one DS frame
constexpr float SCALE_MS = 2 * FRAME_MS;        // the strip's top: two frames

float ms(uint32_t micros) { return float(micros) / 1000.0f; }

void secondTooltip(const remote::FramesReport &r, int secondsAgo)
{
    if (!editor_tooltip::begin())
        return;
    if (secondsAgo == 0)
        ImGui::TextUnformatted("The last second");
    else
        ImGui::Text("%d s ago", secondsAgo);
    ImGui::Separator();
    ImGui::Text("Frames shown  %u", unsigned(r.frames));
    if (r.dropped)
        ImGui::TextColored(ImColor(monitor_style::ERR), "Dropped       %u (an old picture stayed on screen)",
                           unsigned(r.dropped));
    else
        ImGui::TextUnformatted("Dropped       0");
    ImGui::Text("CPU a frame   %.1f ms on average, %.1f ms the slowest (of %.1f)", ms(r.meanMicros),
                ms(r.slowestMicros), FRAME_MS);
    ImGui::Text("The link      %.2f ms a frame", ms(r.linkMicros));
    if (r.polygons || r.vertices)
        ImGui::Text("3D            %u polygons, %u vertices", unsigned(r.polygons), unsigned(r.vertices));
    ImGui::EndTooltip();
}

} // namespace

void DsiPanel::draw(const remote::FramesHistory &frames, bool watching, bool receiver)
{
    ImGui::Begin(WINDOW_ID);
    const int n = frames.count();
    if (n == 0)
    {
        ImGui::TextDisabled(watching && receiver ? "dlrun is running: no game. Play sends one."
                            : watching           ? "Waiting for the DSi's figures (once a second, from a debug build)."
                                     : "Play with the target DSi (Wi-Fi), or Project > Watch the DSi.");
        ImGui::End();
        return;
    }
    const remote::FramesReport &last = frames.at(n - 1);
    ImGui::Text("%u frames, %u dropped; CPU %.1f ms a frame, slowest %.1f ms", unsigned(last.frames),
                unsigned(last.dropped), ms(last.meanMicros), ms(last.slowestMicros));

    // The strip: a minute, newest on the right.
    const float px = ImGui::GetStyle().FontScaleDpi;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float width = std::max(ImGui::GetContentRegionAvail().x, 60 * px);
    const float height = std::max(ImGui::GetContentRegionAvail().y - ImGui::GetStyle().ItemSpacing.y, 40 * px);
    ImGui::InvisibleButton("##strip", {width, height});
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList *draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, {at.x + width, at.y + height}, monitor_style::SUNK);
    auto yOf = [&](float value) { return at.y + height - std::min(value / SCALE_MS, 1.0f) * height; };
    for (float line : {FRAME_MS, SCALE_MS})
        draw->AddLine({at.x, std::round(yOf(line)) + 0.5f}, {at.x + width, std::round(yOf(line)) + 0.5f},
                      monitor_style::LINE);
    draw->AddText({at.x + 3 * px, yOf(FRAME_MS)}, monitor_style::FAINT, "1 frame");

    const float slot = width / float(remote::FramesHistory::SECONDS);
    const float gap = slot > 4 * px ? std::round(px) : 0;
    const int hoveredSlot = hovered ? int((ImGui::GetMousePos().x - at.x) / slot) : -1;
    for (int i = 0; i < n; i++)
    {
        const remote::FramesReport &r = frames.at(i);
        const int s = remote::FramesHistory::SECONDS - n + i; // right-aligned
        const float x0 = std::round(at.x + s * slot), x1 = std::round(at.x + (s + 1) * slot) - gap;
        ImU32 colour = r.dropped ? monitor_style::ERR : monitor_style::BOTTOM;
        if (s == hoveredSlot)
            colour = monitor_style::INK;
        draw->AddRectFilled({x0, yOf(ms(r.meanMicros))}, {x1, at.y + height}, colour);
        const float slowest = std::round(yOf(ms(r.slowestMicros)));
        draw->AddLine({x0, slowest + 0.5f}, {x1, slowest + 0.5f}, r.dropped ? monitor_style::ERR : monitor_style::WARN,
                      std::max(1.0f, std::round(px)));
        if (s == hoveredSlot)
            secondTooltip(r, n - 1 - i);
    }
    ImGui::End();
}
