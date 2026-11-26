#include "editor/panels/scene_tree_panel.h"

#include "editor/app/text_input.h"
#include "editor/document/move_node_command.h"
#include "editor/document/rename_node_command.h"
#include "editor/document/scene_paths.h"
#include "editor/panels/panel_focus.h"

#include <algorithm>

void SceneTreePanel::draw(SceneDocument *doc, OutputLog &log, AppCommandList &commands)
{
    ImGui::Begin("Scene");
    if (!doc || doc->nodeCount() == 0)
    {
        ImGui::TextDisabled("No scene open. Open one from Scenes.");
        outlineFocusedPanel();
        ImGui::End();
        return;
    }
    if (renamingIn_ != doc)
        renaming_ = -1;
    // Panel keys: only while this panel has focus.
    if (doc->selected >= 0 && renaming_ < 0 && ImGui::Shortcut(ImGuiKey_F2))
    {
        renaming_ = doc->selected;
        renamingIn_ = doc;
        newName_ = doc->nodeName(renaming_);
        focusField_ = true;
    }
    pendingMove_ = {};
    drawNode(*doc, 0, log, commands);
    if (pendingMove_.node > 0)
        doc->execute(std::make_unique<MoveNodeCommand>(pendingMove_.node, pendingMove_.parent, pendingMove_.position));
    outlineFocusedPanel();
    ImGui::End();
}

void SceneTreePanel::drawNode(SceneDocument &doc, int index, OutputLog &log, AppCommandList &commands)
{
    const std::vector<int> children = doc.childrenOf(index);
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow |
                               ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;
    if (children.empty())
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if (doc.selected == index)
        flags |= ImGuiTreeNodeFlags_Selected;

    ImGui::PushID(index);
    bool open;
    if (renaming_ == index)
    {
        // The name as a text field, in the row.
        open = ImGui::TreeNodeEx("##row", flags | ImGuiTreeNodeFlags_AllowOverlap, "%s", "");
        ImGui::SameLine();
        if (focusField_)
        {
            ImGui::SetKeyboardFocusHere();
            focusField_ = false;
        }
        ImGui::SetNextItemWidth(-1);
        const bool enter = textInput("##name", newName_, ImGuiInputTextFlags_EnterReturnsTrue |
                                                             ImGuiInputTextFlags_AutoSelectAll);
        const std::string problem = doc.renameProblem(index, newName_);
        if (!problem.empty() && ImGui::IsItemActive())
            ImGui::SetTooltip("%s", problem.c_str());
        if (enter || ImGui::IsItemDeactivatedAfterEdit())
        {
            if (newName_ != doc.nodeName(index))
            {
                if (problem.empty())
                    doc.execute(std::make_unique<RenameNodeCommand>(index, newName_));
                else
                    log.warning("Not renamed: " + problem);
            }
            renaming_ = -1;
        }
        else if (ImGui::IsItemDeactivated()) // Esc, or a click elsewhere without a change
            renaming_ = -1;
    }
    else
    {
        open = ImGui::TreeNodeEx("##row", flags, "%s", doc.nodeName(index).c_str());
        if ((ImGui::IsItemClicked() || ImGui::IsItemClicked(ImGuiMouseButton_Right)) && !ImGui::IsItemToggledOpen())
            doc.select(index);
        if (index > 0 && ImGui::BeginDragDropSource())
        {
            ImGui::SetDragDropPayload("DL_NODE", &index, sizeof index);
            ImGui::TextUnformatted(doc.nodeName(index).c_str());
            ImGui::EndDragDropSource();
        }
        dropTarget(doc, index);
        if (ImGui::BeginPopupContextItem("node"))
        {
            commands.menuItem("node.add");
            commands.menuItem("node.instance");
            ImGui::Separator();
            if (ImGui::MenuItem("Rename", "F2"))
            {
                renaming_ = index;
                renamingIn_ = &doc;
                newName_ = doc.nodeName(index);
                focusField_ = true;
            }
            commands.menuItem("node.duplicate");
            commands.menuItem("node.delete");
            ImGui::EndPopup();
        }
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            renaming_ = index;
            renamingIn_ = &doc;
            newName_ = doc.nodeName(index);
            focusField_ = true;
        }
        ImGui::SameLine();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED), "%s", doc.nodeType(index).c_str());
    }
    if (open && !children.empty())
    {
        for (int child : children)
            drawNode(doc, child, log, commands);
        ImGui::TreePop();
    }
    ImGui::PopID();
}

void SceneTreePanel::dropTarget(SceneDocument &doc, int index)
{
    if (!ImGui::BeginDragDropTarget())
        return;
    const ImGuiPayload *payload =
        ImGui::AcceptDragDropPayload("DL_NODE", ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect);
    if (payload && payload->DataSize == sizeof(int))
    {
        const int dragged = *static_cast<const int *>(payload->Data);
        // Where in the row: upper quarter before, lower quarter after, else inside.
        const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
        const float y = (ImGui::GetMousePos().y - min.y) / std::max(1.0f, max.y - min.y);
        enum class Zone { Before, Inside, After } zone = y < 0.25f ? Zone::Before : y > 0.75f ? Zone::After : Zone::Inside;
        if (index == 0)
            zone = Zone::Inside; // nothing goes beside the root
        const bool intoItself = scene_paths::isInside(doc.nodePath(index), doc.nodePath(dragged));
        if (dragged != index && !intoItself)
        {
            ImDrawList *draw = ImGui::GetWindowDrawList();
            if (zone == Zone::Inside)
                draw->AddRect(min, max, monitor_style::BOTTOM, 0, 0, 2.0f);
            else
            {
                const float ly = zone == Zone::Before ? min.y : max.y;
                draw->AddLine({min.x, ly}, {max.x, ly}, monitor_style::BOTTOM, 2.0f);
            }
            if (payload->IsDelivery())
            {
                if (zone == Zone::Inside)
                    pendingMove_ = {dragged, index, -1};
                else
                {
                    const int parent = doc.parentOf(index);
                    std::vector<int> siblings = doc.childrenOf(parent);
                    siblings.erase(std::remove(siblings.begin(), siblings.end(), dragged), siblings.end());
                    const int at = int(std::find(siblings.begin(), siblings.end(), index) - siblings.begin());
                    pendingMove_ = {dragged, parent, zone == Zone::Before ? at : at + 1};
                }
            }
        }
    }
    ImGui::EndDragDropTarget();
}
