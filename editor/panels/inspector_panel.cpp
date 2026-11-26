#include "editor/panels/inspector_panel.h"

#include "editor/app/text_input.h"
#include "editor/document/set_properties_command.h"
#include "editor/document/set_property_command.h"
#include "editor/panels/panel_focus.h"

#include <optional>
#include <vector>

namespace {

// A value typed into a field: JSON, or nullopt with the reason.
std::optional<OrderedJson> parseValue(const std::string &text, std::string &problem)
{
    try
    {
        return OrderedJson::parse(text);
    }
    catch (const OrderedJson::parse_error &)
    {
        problem = "'" + text + "' isn't a value: numbers (2.5), [x, y], true / false, or \"text\" in quotes";
        return std::nullopt;
    }
}

} // namespace

void InspectorPanel::draw(SceneDocument *doc, OutputLog &log)
{
    ImGui::Begin("Inspector");
    if (!doc || doc->selected < 0 || doc->selected >= doc->nodeCount())
    {
        ImGui::TextDisabled("Nothing selected.");
        outlineFocusedPanel();
        ImGui::End();
        return;
    }
    const int index = doc->selected;
    if (editingIn_ != doc || editingNode_ != index)
    {
        editingKey_.clear();
        problem_.clear();
    }

    if (!doc->selectedInner.empty())
    {
        drawInner(*doc);
        outlineFocusedPanel();
        ImGui::End();
        return;
    }

    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.15f);
    ImGui::TextUnformatted(doc->nodeName(index).c_str());
    ImGui::PopFont();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::BOTTOM), "%s", doc->nodeType(index).c_str());
    if (index > 0)
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED), "path: %s", doc->nodePath(index).c_str());
    ImGui::Separator();

    const OrderedJson &node = doc->node(index);
    std::vector<std::string> keys;
    if (node.contains("props") && node["props"].is_object())
        for (auto it = node["props"].begin(); it != node["props"].end(); ++it)
            keys.push_back(it.key());

    std::optional<std::string> remove;
    if (ImGui::BeginTable("props", 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg))
    {
        ImGui::TableSetupColumn("property", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 1.8f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
        for (const std::string &key : keys)
        {
            ImGui::PushID(key.c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(key.c_str());
            ImGui::TableNextColumn();

            const bool editing = editingIn_ == doc && editingNode_ == index && editingKey_ == key;
            std::string shown = compactJson(node["props"][key]);
            std::string &text = editing ? editText_ : shown;
            ImGui::SetNextItemWidth(-1);
            textInput("##value", text);
            if (ImGui::IsItemActivated())
            {
                editingIn_ = doc;
                editingNode_ = index;
                editingKey_ = key;
                editText_ = compactJson(node["props"][key]);
                problem_.clear();
            }
            if (ImGui::IsItemDeactivatedAfterEdit() && editing)
            {
                std::string problem;
                std::optional<OrderedJson> value = parseValue(editText_, problem);
                if (!value)
                    problem_ = key + ": " + problem;
                else if (*value != node["props"][key])
                    doc->execute(std::make_unique<SetPropertyCommand>(index, key, *value));
                editingKey_.clear();
            }
            else if (ImGui::IsItemDeactivated() && editing)
                editingKey_.clear(); // Esc: the value stays as it was

            ImGui::TableNextColumn();
            if (ImGui::SmallButton("x"))
                remove = key;
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Remove %s (back to its default)", key.c_str());
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (remove)
        doc->execute(std::make_unique<SetPropertyCommand>(index, *remove, std::nullopt));
    if (keys.empty())
        ImGui::TextDisabled("No properties set: every one has its default.");

    // A property not in the file yet.
    ImGui::Spacing();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.35f);
    textInput("##newkey", newKey_, 0, "property");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize("Add").x -
                            ImGui::GetStyle().FramePadding.x * 2 - ImGui::GetStyle().ItemSpacing.x);
    const bool enter = textInput("##newvalue", newValue_, ImGuiInputTextFlags_EnterReturnsTrue, "value");
    ImGui::SameLine();
    if ((ImGui::Button("Add") || enter) && !newKey_.empty())
    {
        std::string problem;
        if (std::optional<OrderedJson> value = parseValue(newValue_, problem))
        {
            doc->execute(std::make_unique<SetPropertyCommand>(index, newKey_, *value));
            newKey_.clear();
            newValue_.clear();
            problem_.clear();
        }
        else
            problem_ = newKey_ + ": " + problem;
    }
    if (!problem_.empty())
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::ERR), "%s", problem_.c_str());
    ImGui::TextDisabled("Property names and values are checked when the game builds (typed fields: step 3d).");
    (void)log;
    outlineFocusedPanel();
    ImGui::End();
}

// A node inside an instance (selected on the canvas): its overrides on the instance node.
// Typed fields for it, and every property of its type, come with 3d.
void InspectorPanel::drawInner(SceneDocument &doc)
{
    const int owner = doc.selected;
    const std::string &inner = doc.selectedInner;
    const size_t slash = inner.rfind('/');
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.15f);
    ImGui::TextUnformatted(slash == std::string::npos ? inner.c_str() : inner.c_str() + slash + 1);
    ImGui::PopFont();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::BOTTOM), "inside %s (%s)",
                       doc.nodeName(owner).c_str(), doc.nodeType(owner).c_str());
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED), "path: %s", doc.selectedPath().c_str());
    ImGui::Separator();
    ImGui::TextWrapped("Changes to it are saved as overrides on '%s'; its own scene file is left as it is.",
                       doc.nodeName(owner).c_str());
    ImGui::Spacing();

    const OrderedJson &node = doc.node(owner);
    const OrderedJson *overrides = node.contains("overrides") && node["overrides"].contains(inner)
                                       ? &node["overrides"][inner]
                                       : nullptr;
    if (!overrides || !overrides->is_object() || overrides->empty())
    {
        ImGui::TextDisabled("No overrides: it is as its scene places it.");
        return;
    }
    std::optional<std::string> reset;
    if (ImGui::BeginTable("overrides", 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg))
    {
        ImGui::TableSetupColumn("property", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 1.8f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
        for (auto it = overrides->begin(); it != overrides->end(); ++it)
        {
            ImGui::PushID(it.key().c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(it.key().c_str());
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(compactJson(it.value()).c_str());
            ImGui::TableNextColumn();
            if (ImGui::Button("x", {ImGui::GetFrameHeight(), 0}))
                reset = it.key();
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Remove the override (back to what its scene says)");
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (reset)
    {
        OrderedJson values = OrderedJson::object();
        values[*reset] = nullptr; // null: remove it
        doc.execute(std::make_unique<SetPropertiesCommand>(owner, inner, std::move(values), "Reset " + *reset));
    }
}
