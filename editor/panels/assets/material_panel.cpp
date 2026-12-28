#include "editor/panels/assets/material_panel.h"

#include "duality/asset_pipeline/project/text_file.h"
#include "duality/pc_tools/monitor/monitor_style.h"
#include "editor/project/game_folder/material_text.h"
#include "editor/project/node_types/material_fields.h"
#include "editor/widgets/editor_metrics.h"

#include "imgui.h"

#include <fstream>

namespace fs = std::filesystem;

namespace {

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

fs::path diskPath(const std::string &utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }

void wrapped(ImU32 c, const std::string &text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, colour(c));
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopStyleColor();
}

} // namespace

void MaterialPanel::show(const std::string &text)
{
    text_ = text;
    values_ = OrderedJson::parse(text, nullptr, false, true);
    problems_.clear();
    ConvertedMaterial material;
    std::vector<std::string> errors;
    // Texture names aren't checked here: the converter and the build do.
    const bool good = parseMaterial("", text, {}, material, errors);
    for (const std::string &e : errors)
        problems_.push_back(e.substr(e.rfind(": error: ", 0) == 0 ? 9 : 0));
    material.name = name_;
    if (good)
        changed_ = std::move(material);
}

void MaterialPanel::load(const std::string &absolutePath)
{
    path_ = absolutePath;
    std::error_code ec;
    loadedTime_ = fs::last_write_time(diskPath(absolutePath), ec);
    undo_.clear();
    redo_.clear();
    error_.clear();
    writeError_.clear();
    std::string text;
    if (!readTextFile(absolutePath, text))
        error_ = "The file can't be read.";
    show(text);
    changed_.reset(); // as the assets have it, or will once they convert again
    saved_ = text_;
    if (error_.empty() && !values_.is_object())
        error_ = "It isn't a JSON object. Fix it in your code editor (Edit).";
}

void MaterialPanel::write()
{
    std::ofstream out(diskPath(path_), std::ios::binary | std::ios::trunc);
    out << text_;
    out.close();
    writeError_ = out ? "" : "The file can't be written: the change isn't saved.";
    std::error_code ec;
    loadedTime_ = fs::last_write_time(diskPath(path_), ec);
    saved_ = text_;
    written_.push_back(path_);
}

void MaterialPanel::step(std::vector<std::string> &from, std::vector<std::string> &to)
{
    if (from.empty())
        return;
    to.push_back(saved_);
    const std::string text = from.back();
    from.pop_back();
    show(text);
    write();
}

void MaterialPanel::row(const CatalogMember &m, const std::vector<std::string> &values, const TypeCatalog &catalog,
                        const InspectorChoices &choices, ImFont *bold)
{
    const bool isSet = values_.contains(m.name);
    const OrderedJson value = isSet ? values_[m.name] : m.defaultValue;
    ImGui::PushID(m.name.c_str());
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    propertyNameCell(m, isSet ? bold : nullptr, monitor_style::INK, bold, "");
    ImGui::TableNextColumn();
    std::optional<OrderedJson> edited = values.empty() ? editor_.draw(m, value, catalog, choices)
                                                       : editor_.pick(value, values, values, false);
    ImGui::TableNextColumn();
    if (isSet)
    {
        if (ImGui::Button("x", {ImGui::GetFrameHeight(), 0}))
            edited = OrderedJson(nullptr);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Back to the default");
    }
    ImGui::PopID();
    if (!edited)
        return;
    if (*edited == m.defaultValue || *edited == "") // the default isn't written; no name is none
        edited = OrderedJson(nullptr);
    if (const std::optional<std::string> text = withMaterialValue(text_, m.name, *edited); text && *text != text_)
        show(*text);
}

void MaterialPanel::draw(const std::string &absolutePath, const std::string &name, const TypeCatalog &catalog,
                         const InspectorChoices &choices, ImFont *bold)
{
    std::error_code ec;
    if (absolutePath != path_ || fs::last_write_time(diskPath(absolutePath), ec) != loadedTime_)
    {
        if (absolutePath != path_ && text_ != saved_)
            write(); // the last one's edit, still held when this one was selected
        name_ = name;
        load(absolutePath); // another file, or this one changed outside
    }
    if (!error_.empty())
    {
        wrapped(monitor_style::ERR, error_);
        return;
    }

    ImGui::BeginDisabled(undo_.empty());
    if (ImGui::Button("Undo"))
        step(undo_, redo_);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(redo_.empty());
    if (ImGui::Button("Redo"))
        step(redo_, undo_);
    ImGui::EndDisabled();
    // While the Inspector has the focus, these keys are this material's (focused routes win over the
    // editor's global scene undo).
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z))
        step(undo_, redo_);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y))
        step(redo_, undo_);
    wrapped(monitor_style::FAINT, "The canvas shows each change on the meshes that use it.");
    for (const std::string &p : problems_)
        wrapped(monitor_style::ERR, p);
    if (!writeError_.empty())
        wrapped(monitor_style::ERR, writeError_);

    const std::vector<MaterialField> &fields = materialFields();
    for (size_t i = 0; i < fields.size();)
    {
        const std::string &group = fields[i].member.group;
        size_t end = i;
        while (end < fields.size() && fields[end].member.group == group)
            end++;
        if (ImGui::CollapsingHeader(group.c_str(), ImGuiTreeNodeFlags_DefaultOpen) &&
            ImGui::BeginTable(group.c_str(), 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg))
        {
            ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 1.15f);
            ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 1.2f);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
            for (size_t k = i; k < end; k++)
                row(fields[k].member, fields[k].values, catalog, choices, bold);
            ImGui::EndTable();
        }
        i = end;
    }

    if (text_ != saved_ && !ImGui::IsAnyItemActive())
    {
        constexpr size_t HISTORY = 200;
        undo_.push_back(saved_);
        if (undo_.size() > HISTORY)
            undo_.erase(undo_.begin());
        redo_.clear();
        write();
    }
}
