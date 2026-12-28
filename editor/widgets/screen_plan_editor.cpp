#include "editor/widgets/screen_plan_editor.h"

#include "duality/pc_tools/monitor/monitor_style.h"

#include "imgui.h"

#include <cstring>

namespace {

// The roles each BG can take (screen_plan.h): text or 3D on BG0, text on BG1, pictures on BG2 / BG3.
constexpr LayerRole BG0_ROLES[3] = {LayerRole::Off, LayerRole::Debug, LayerRole::ThreeD};
constexpr LayerRole BG1_ROLES[2] = {LayerRole::Off, LayerRole::Labels};
constexpr LayerRole PICTURE_ROLES[4] = {LayerRole::Off, LayerRole::Image, LayerRole::Bitmap, LayerRole::Camera};

const char *roleHelp(LayerRole r)
{
    switch (r)
    {
    case LayerRole::Off: return "Nothing: its video memory goes to the other layers.";
    case LayerRole::Debug: return "debug::printAt's text.";
    case LayerRole::Labels: return "Every Label on the screen.";
    case LayerRole::Image: return "Tiles (Background2D, TileMapLayer, Keyboard): they turn and scale; tiles from the pool.";
    case LayerRole::Bitmap: return "A picture with a colour per pixel (a bitmap Background2D, a canvas): 256x256, 64 KB.";
    case LayerRole::ThreeD: return "The 3D picture. Only the main engine draws 3D: on the other screen BG0 stays off.";
    case LayerRole::Camera:
        return "A DSi camera's live picture (a Background2D with a camera texture): 256x192, 96 KB, so no "
               "labels beside it. The main engine's only: Off on the other screen.";
    }
    return "";
}

} // namespace

bool drawScreenPlanEditor(ScreenPlanSpec &spec, const VramRecipe &recipe, std::string &problem)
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
            const LayerRole *roles = bg == 0 ? BG0_ROLES : bg == 1 ? BG1_ROLES : PICTURE_ROLES;
            const int count = bg == 0 ? 3 : bg == 1 ? 2 : 4;
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
            if (ImGui::BeginCombo("##role", roleName(spec.roles[bg])))
            {
                for (int i = 0; i < count; i++)
                {
                    if (ImGui::Selectable(roleName(roles[i]), roles[i] == spec.roles[bg]) && roles[i] != spec.roles[bg])
                    {
                        spec.roles[bg] = roles[i];
                        const bool named = roleHasName(roles[i]);
                        if (!named)
                            spec.names[bg].clear();
                        else if (spec.names[bg].empty())
                            spec.names[bg] = bg == 2 ? "Front" : "Back";
                        changed = true;
                    }
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("%s", roleHelp(roles[i]));
                }
                ImGui::EndCombo();
            }
            ImGui::TableNextColumn();
            if (roleHasName(spec.roles[bg]))
            {
                char name[32];
                std::strncpy(name, spec.names[bg].c_str(), sizeof name - 1);
                name[sizeof name - 1] = '\0';
                ImGui::SetNextItemWidth(-1);
                if (ImGui::InputText("##name", name, sizeof name))
                    spec.names[bg] = name;
                changed |= ImGui::IsItemDeactivatedAfterEdit();
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Nodes on this layer name it in their `layer`.");
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    // Checked on both screens with the recipe (a Dual scene's plan is both screens').
    const ScreenPlan plan = toScreenPlan(spec);
    const VramAssignment vram = assignVram(recipe);
    problem.clear();
    for (Engine e : {Engine::Main, Engine::Sub})
    {
        const VramLayout layout = layoutVram(plan, vram.engines[int(e)]);
        if (!layout.ok() && problem.empty())
            problem = std::string(e == Engine::Main ? "top" : "bottom") + " screen: " + layout.problem;
    }
    const VramLayout top = layoutVram(plan, vram.engines[int(Engine::Main)]);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED), "VRAM recipe: %s",
                       vramRecipeLabel(recipe).c_str());
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Which video memory bank is for what (docs/learning/3d.html, section 5): the project's "
                             "\"vramRecipe\", or a scene's own.");
    if (!problem.empty())
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::ERR), "Doesn't fit (%s)", problem.c_str());
    else if (top.poolTiles > 0)
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED),
                           "Image layers share a pool of %d tiles (of 1024).", top.poolTiles);
    return changed;
}
