#include "editor/panels/scene/groups_panel.h"

#include "duality/pc_tools/monitor/monitor_style.h"
#include "editor/document/scene_queries/node_groups.h"
#include "editor/document/value_edits/set_group_membership_command.h"
#include "editor/widgets/editor_checkbox.h"
#include "editor/widgets/editor_metrics.h"
#include "editor/widgets/panel_focus.h"
#include "editor/widgets/text_input.h"

#include <algorithm>

namespace {

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

bool contains(const std::vector<std::string> &list, const std::string &s)
{
    return std::find(list.begin(), list.end(), s) != list.end();
}

} // namespace

void GroupsPanel::draw(SceneDocument *doc, const SceneTextSource &sources)
{
    if (!ImGui::Begin(WINDOW_ID)) // hidden (another tab of its dock, or collapsed): nothing to work out
    {
        ImGui::End();
        return;
    }
    if (!doc || doc->selected < 0 || !doc->selectedInner.empty())
    {
        ImGui::TextDisabled(doc && !doc->selectedInner.empty() ? "A node inside an instance: set its groups in its own scene."
                                                               : "Select a node to see its groups.");
        outlineFocusedPanel();
        ImGui::End();
        return;
    }
    std::vector<int> nodes{doc->selected};
    nodes.insert(nodes.end(), doc->alsoSelected.begin(), doc->alsoSelected.end());

    // Which nodes it acts on
    ImGui::TextUnformatted(doc->nodeName(doc->selected).c_str());
    if (nodes.size() > 1)
    {
        ImGui::SameLine();
        ImGui::TextColored(colour(monitor_style::MUTED), "and %d other nodes", int(nodes.size()) - 1);
    }
    ImGui::Separator();
    ImGui::PushID("groups");

    // Groups the selected node's scene gives it (an instance), unless it has them itself too
    const std::vector<std::string> own = node_groups::own(doc->file(), doc->selected);
    std::vector<std::string> inherited;
    for (const std::string &g : node_groups::fromInstance(doc->file(), doc->selected, sources))
        if (!contains(own, g))
            inherited.push_back(g);
    if (!inherited.empty())
    {
        ImGui::SeparatorText("From its scene");
        for (const std::string &g : inherited)
        {
            ImGui::TextColored(colour(monitor_style::BOTTOM), "%s", g.c_str());
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Set by its scene; remove it there.");
        }
    }

    // Every group of this scene file: ticked when every selected node is in it
    ImGui::SeparatorText("In this scene");
    const std::vector<node_groups::SceneGroup> groups = node_groups::inScene(doc->file());
    if (groups.empty())
        ImGui::TextDisabled("No groups yet.");
    std::string toggled;
    bool toggledIn = false;
    for (const node_groups::SceneGroup &g : groups)
    {
        int in = 0;
        for (int n : nodes)
            in += contains(node_groups::own(doc->file(), n), g.name) ? 1 : 0;
        bool ticked = in == int(nodes.size());
        if (editor_checkbox::draw(g.name.c_str(), &ticked))
        {
            toggled = g.name;
            toggledIn = ticked;
        }
        if (ImGui::IsItemHovered())
        {
            if (nodes.size() == 1)
                ImGui::SetTooltip(ticked ? "Take it out of '%s'" : "Put it in '%s'", g.name.c_str());
            else
                ImGui::SetTooltip("%d of the %d selected nodes are in '%s'. Click to %s", in, int(nodes.size()),
                                  g.name.c_str(), ticked ? "take them all out" : "put them all in");
        }
        ImGui::SameLine(0, editor_metrics::betweenGroups());
        ImGui::TextColored(colour(monitor_style::MUTED), g.nodes == 1 ? "%d node" : "%d nodes", g.nodes);
    }
    if (!toggled.empty())
        doc->execute(std::make_unique<SetGroupMembershipCommand>(nodes, toggled, toggledIn));

    // A new group for every selected node: Enter or Add
    ImGui::Dummy({0, editor_metrics::inGroup()});
    const std::string problem = node_groups::problem(newGroup_);
    ImGui::SetNextItemWidth(-ImGui::CalcTextSize("Add").x - ImGui::GetStyle().FramePadding.x * 2 -
                            editor_metrics::inGroup());
    bool add = textInput("##new", newGroup_, ImGuiInputTextFlags_EnterReturnsTrue, "group name, like burnable");
    ImGui::SameLine(0, editor_metrics::inGroup());
    ImGui::BeginDisabled(!problem.empty());
    add = ImGui::Button("Add") || add;
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", !problem.empty() ? problem.c_str()
                                                  : nodes.size() > 1 ? "Put every selected node in this group"
                                                                     : "Put this node in the group; the game finds it with "
                                                                       "tree()->forEachInGroup(\"name\", ...)");
    if (add && problem.empty())
    {
        doc->execute(std::make_unique<SetGroupMembershipCommand>(nodes, newGroup_, true));
        newGroup_.clear();
    }

    ImGui::PopID();
    outlineFocusedPanel();
    ImGui::End();
}
