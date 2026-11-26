#include "editor/panels/scene_tree_panel.h"

#include "editor/app/text_input.h"
#include "editor/document/rename_node_command.h"
#include "editor/panels/panel_focus.h"

void SceneTreePanel::draw(SceneDocument *doc, OutputLog &log)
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
    drawNode(*doc, 0, log);
    outlineFocusedPanel();
    ImGui::End();
}

void SceneTreePanel::drawNode(SceneDocument &doc, int index, OutputLog &log)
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
        if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
            doc.select(index);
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
            drawNode(doc, child, log);
        ImGui::TreePop();
    }
    ImGui::PopID();
}
