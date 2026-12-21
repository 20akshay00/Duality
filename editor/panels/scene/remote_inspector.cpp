#include "editor/panels/scene/remote_inspector.h"
#include "duality/pc_tools/monitor/monitor_style.h"
#include "editor/widgets/panel_focus.h"
#include <algorithm>
#include <set>
#include <vector>

namespace {

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

} // namespace

void RemoteInspector::row(RemoteScene &remote, const CatalogMember &m, const RemoteNodeValues &values,
                          const TypeCatalog &catalog, const InspectorChoices &choices, ImFont *bold)
{
    const bool readOnly = values.readOnly.count(m.name) > 0;
    const OrderedJson &value = values.values[m.name];
    ImGui::PushID(m.name.c_str());
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    propertyNameCell(m, nullptr, readOnly ? monitor_style::MUTED : monitor_style::INK, bold,
                     readOnly ? "Set when the scene loads: it can't be changed while the game runs." : "");
    ImGui::TableNextColumn();
    ImGui::BeginDisabled(readOnly);
    if (std::optional<OrderedJson> changed = editor_.draw(m, value, catalog, choices); changed && !readOnly)
        remote.set(m.name, changed->is_null() ? m.defaultValue : *changed); // "x" there: back to the default
    ImGui::EndDisabled();
    ImGui::PopID();
}

void RemoteInspector::draw(RemoteScene &remote, const TypeCatalog &catalog, const InspectorChoices &choices,
                           ImFont *bold)
{
    ImGui::Begin("Inspector");
    const std::optional<RemoteNodeValues> &values = remote.selectedValues();
    if (!remote.selected())
        ImGui::TextDisabled("Select a node in the Scene panel's Remote tree.");
    else if (!values)
        ImGui::TextDisabled("Asking the game...");
    else if (values->gone)
        ImGui::TextDisabled("The node has left the game's tree.");
    if (!remote.selected() || !values || values->gone)
    {
        outlineFocusedPanel();
        ImGui::End();
        return;
    }

    // The header: name, type, path, and what an edit does.
    const std::string path = remote.selectedPath();
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.15f);
    ImGui::TextUnformatted(path.empty() ? "?" : path.substr(path.rfind('/') + 1).c_str());
    ImGui::PopFont();
    const CatalogType *type = catalog.find(values->type);
    ImGui::TextColored(colour(monitor_style::BOTTOM), "%s%s   in the running game", values->type.c_str(),
                       type && type->game ? "  #" : "");
    ImGui::TextColored(colour(monitor_style::MUTED), "Changes last until Play stops.");
    if (!values->error.empty())
    {
        ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::WARN));
        ImGui::TextWrapped("Not set: %s", values->error.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::Separator();

    auto table = [&](const std::vector<const CatalogMember *> &members) {
        if (members.empty() ||
            !ImGui::BeginTable("props", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg))
            return;
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 1.15f);
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        for (const CatalogMember *m : members)
            row(remote, *m, *values, catalog, choices, bold);
        ImGui::EndTable();
    };
    // @showIf: shown while the other property has one of the values, as in the Inspector.
    auto shown = [&](const CatalogMember &m) {
        if (!values->values.contains(m.name))
            return false;
        if (m.showIf.empty() || !values->values.contains(m.showIf))
            return true;
        const OrderedJson &v = values->values[m.showIf];
        const std::string now = v.is_string() ? v.get<std::string>() : compactJson(v);
        return std::find(m.showIfValues.begin(), m.showIfValues.end(), now) != m.showIfValues.end();
    };

    // Each class's properties, base first; groups fold.
    std::set<std::string> known;
    for (const CatalogType *c : catalog.chain(values->type))
    {
        if (c->properties.empty())
            continue;
        ImGui::PushID(c->name.c_str());
        const std::string heading = c->game ? c->name + "  #" : c->name;
        std::vector<const CatalogMember *> plain;
        std::vector<std::string> groups;
        for (const CatalogMember &m : c->properties)
        {
            known.insert(m.name);
            if (!shown(m))
                continue;
            if (m.group.empty())
                plain.push_back(&m);
            else if (std::find(groups.begin(), groups.end(), m.group) == groups.end())
                groups.push_back(m.group);
        }
        if (ImGui::CollapsingHeader(heading.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
        {
            table(plain);
            for (const std::string &g : groups)
            {
                std::vector<const CatalogMember *> inGroup;
                for (const CatalogMember &m : c->properties)
                    if (m.group == g && shown(m))
                        inGroup.push_back(&m);
                if (ImGui::TreeNodeEx((g + "###" + g).c_str(), ImGuiTreeNodeFlags_SpanAvailWidth))
                {
                    table(inGroup);
                    ImGui::TreePop();
                }
            }
        }
        ImGui::PopID();
    }

    // What the game has that the catalog doesn't know (a type changed since the last build): as JSON.
    std::vector<CatalogMember> others;
    for (auto it = values->values.begin(); it != values->values.end(); ++it)
        if (!known.count(it.key()))
        {
            CatalogMember m;
            m.name = it.key();
            others.push_back(m);
        }
    if (!others.empty())
    {
        ImGui::SeparatorText("Not in the editor's types (build the game)");
        std::vector<const CatalogMember *> list;
        for (const CatalogMember &m : others)
            list.push_back(&m);
        ImGui::PushID("others");
        table(list);
        ImGui::PopID();
    }
    outlineFocusedPanel();
    ImGui::End();
}
