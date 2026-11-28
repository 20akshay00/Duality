#include "editor/panels/screen_plan_editor.h"

#include "duality/platform/pc/monitor/monitor_style.h"
#include "editor/app/editor_tooltip.h"

#include "imgui.h"

#include <cstring>

namespace {

// The roles each BG can take (screen_plan.h): text on BG0 / BG1, pictures on BG2 / BG3.
constexpr LayerRole TEXT_ROLES[2][2] = {{LayerRole::Off, LayerRole::Debug}, {LayerRole::Off, LayerRole::Labels}};
constexpr LayerRole PICTURE_ROLES[3] = {LayerRole::Off, LayerRole::Image, LayerRole::Bitmap};

const char *roleHelp(LayerRole r)
{
    switch (r)
    {
    case LayerRole::Off: return "Nothing: its video memory goes to the other layers.";
    case LayerRole::Debug: return "debug::printAt's text.";
    case LayerRole::Labels: return "Every Label on the screen.";
    case LayerRole::Image: return "Tiles (Background2D, TileMapLayer, Keyboard): they turn and scale; tiles from the pool.";
    case LayerRole::Bitmap: return "A picture with a colour per pixel (a bitmap Background2D, a canvas): 256x256, 64 KB.";
    }
    return "";
}

} // namespace

bool drawScreenPlanEditor(ScreenPlanSpec &spec, std::string &problem)
{
    bool changed = false;
    if (ImGui::BeginTable("##plan", 3, ImGuiTableFlags_SizingFixedFit))
    {
        ImGui::TableSetupColumn("Layer");
        ImGui::TableSetupColumn("Role");
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch);
        for (int bg = 0; bg < BG_COUNT; bg++)
        {
            ImGui::PushID(bg);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::Text("BG%d", bg);
            ImGui::TableNextColumn();
            const LayerRole *roles = bg < 2 ? TEXT_ROLES[bg] : PICTURE_ROLES;
            const int count = bg < 2 ? 2 : 3;
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
            if (ImGui::BeginCombo("##role", roleName(spec.roles[bg])))
            {
                for (int i = 0; i < count; i++)
                {
                    if (ImGui::Selectable(roleName(roles[i]), roles[i] == spec.roles[bg]) && roles[i] != spec.roles[bg])
                    {
                        spec.roles[bg] = roles[i];
                        const bool named = roles[i] == LayerRole::Image || roles[i] == LayerRole::Bitmap;
                        if (!named)
                            spec.names[bg].clear();
                        else if (spec.names[bg].empty())
                            spec.names[bg] = bg == 2 ? "Front" : "Back";
                        changed = true;
                    }
                    if (ImGui::IsItemHovered())
                        editor_tooltip::text("%s", roleHelp(roles[i]));
                }
                ImGui::EndCombo();
            }
            ImGui::TableNextColumn();
            if (spec.roles[bg] == LayerRole::Image || spec.roles[bg] == LayerRole::Bitmap)
            {
                char name[32];
                std::strncpy(name, spec.names[bg].c_str(), sizeof name - 1);
                name[sizeof name - 1] = '\0';
                ImGui::SetNextItemWidth(-1);
                if (ImGui::InputText("##name", name, sizeof name))
                    spec.names[bg] = name;
                changed |= ImGui::IsItemDeactivatedAfterEdit();
                if (ImGui::IsItemHovered())
                    editor_tooltip::text("Nodes on this layer name it in their `layer`.");
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    const VramLayout layout = layoutVram(toScreenPlan(spec));
    problem = layout.ok() ? "" : layout.problem;
    if (!layout.ok())
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::ERR), "Doesn't fit: %s", layout.problem);
    else if (layout.poolTiles > 0)
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED),
                           "Image layers share a pool of %d tiles (of 1024).", layout.poolTiles);
    return changed;
}
