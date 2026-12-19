#include "editor/panels/item_table_tab.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/pc_tools/monitor/monitor_style.h"
#include "editor/widgets/text_input.h"
#include "imgui.h"
#include "imgui_internal.h" // GetActiveID: a field being typed in keeps its text

#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

void problemLine(const std::string &text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::ERR));
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopStyleColor();
}

std::string trimmed(const std::string &s)
{
    const size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// "key, quest" <-> the tags.
std::string tagsText(const ItemEntry &item)
{
    std::string out;
    for (const std::string &t : item.tags)
        out += (out.empty() ? "" : ", ") + t;
    return out;
}

// "price=30, heal=20" <-> the data. Returns a problem ("" if the text reads).
std::string dataText(const ItemEntry &item)
{
    std::string out;
    for (const auto &[key, value] : item.data)
        out += (out.empty() ? "" : ", ") + key + "=" + std::to_string(value);
    return out;
}

std::vector<std::string> commaParts(const std::string &text)
{
    std::vector<std::string> parts;
    std::stringstream in(text);
    std::string part;
    while (std::getline(in, part, ','))
        if (!trimmed(part).empty())
            parts.push_back(trimmed(part));
    return parts;
}

std::string readTags(const std::string &text, std::vector<std::string> &out)
{
    out.clear();
    for (const std::string &t : commaParts(text))
    {
        if (std::string p = itemNameProblem(t); !p.empty())
            return "tag \"" + t + "\": " + p;
        out.push_back(t);
    }
    return "";
}

std::string readData(const std::string &text, std::vector<std::pair<std::string, int32_t>> &out)
{
    out.clear();
    for (const std::string &part : commaParts(text))
    {
        const size_t eq = part.find('=');
        const std::string key = trimmed(part.substr(0, eq));
        if (std::string p = itemNameProblem(key); !p.empty() || eq == std::string::npos)
            return "\"" + part + "\": write name=number (price=30)";
        try
        {
            size_t used = 0;
            const std::string number = trimmed(part.substr(eq + 1));
            const long long v = std::stoll(number, &used);
            if (used != number.size() || v < INT32_MIN || v > INT32_MAX)
                throw std::out_of_range("");
            out.push_back({key, int32_t(v)});
        }
        catch (const std::exception &)
        {
            return "\"" + part + "\": the value must be a whole number (32 bits)";
        }
    }
    return "";
}

} // namespace

void ItemTableTab::open(const std::string &projectFolder)
{
    folder_ = projectFolder;
    table_ = ItemTableFile{};
    fileError_.clear();
    problem_.clear();
    newId_.clear();
    selected_ = draftsOf_ = -1;
    idDrafts_.clear();
    std::ifstream in(utf8Path(folder_ + "/items.json"), std::ios::binary);
    if (!in)
        return; // no file yet: an empty table
    std::stringstream text;
    text << in.rdbuf();
    std::vector<std::string> errors;
    if (!readItemTableFile(text.str(), table_, errors))
        fileError_ = "items.json: " + errors.front();
}

void ItemTableTab::draw(OutputLog &log)
{
    if (!fileError_.empty())
    {
        problemLine(fileError_);
        problemLine("Fix it in a text editor, then open this window again.");
        return;
    }
    ImGui::TextWrapped("The kinds of item the game has. Code and ink name them by id (bag.add(\"potion\")); the player "
                       "sees the name. Saves keep items by id: changing an id drops that item from older saves.");
    ImGui::Spacing();

    bool changed = false;
    int remove = -1;
    idDrafts_.resize(table_.items.size());
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit |
                                  ImGuiTableFlags_ScrollY;
    const float font = ImGui::GetFontSize();
    if (ImGui::BeginTable("##items", 5, flags, {0, font * 14}))
    {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Id", ImGuiTableColumnFlags_WidthFixed, font * 8);
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Max", ImGuiTableColumnFlags_WidthFixed, font * 4);
        ImGui::TableSetupColumn("Icon", ImGuiTableColumnFlags_WidthFixed, font * 4);
        ImGui::TableSetupColumn("##remove", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableHeadersRow();
        if (ImGui::TableGetHoveredColumn() >= 0 && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("Max: the most one bag holds (0: no limit). Icon: a frame in the game's icon sheet.");
        for (size_t i = 0; i < table_.items.size(); ++i)
        {
            ItemEntry &item = table_.items[i];
            ImGui::PushID(int(i));
            ImGui::TableNextRow();
            if (int(i) == selected_)
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(ImGuiCol_Header));
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            if (ImGui::GetActiveID() != ImGui::GetID("##id"))
                idDrafts_[i] = item.id;
            textInput("##id", idDrafts_[i]);
            if (ImGui::IsItemActivated())
                selected_ = int(i);
            if (ImGui::IsItemDeactivatedAfterEdit() && idDrafts_[i] != item.id)
            {
                problem_ = itemIdProblem(table_, idDrafts_[i], int(i));
                if (problem_.empty())
                {
                    item.id = idDrafts_[i];
                    changed = true;
                }
            }
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            textInput("##name", item.name, 0, item.id.c_str());
            if (ImGui::IsItemActivated())
                selected_ = int(i);
            changed |= ImGui::IsItemDeactivatedAfterEdit();
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            int max = item.max;
            ImGui::InputInt("##max", &max, 0, 0);
            if (ImGui::IsItemDeactivatedAfterEdit())
            {
                item.max = max < 0 ? 0 : max;
                changed = true;
            }
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            int icon = item.icon;
            ImGui::InputInt("##icon", &icon, 0, 0);
            if (ImGui::IsItemDeactivatedAfterEdit())
            {
                item.icon = icon < 0 ? 0 : icon > 65535 ? 65535 : icon;
                changed = true;
            }
            ImGui::TableNextColumn();
            if (ImGui::SmallButton("Remove"))
                remove = int(i);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (remove >= 0)
    {
        table_.items.erase(table_.items.begin() + remove);
        idDrafts_.clear();
        selected_ = draftsOf_ = -1;
        changed = true;
    }

    ImGui::Spacing();
    ImGui::SetNextItemWidth(font * 8);
    const bool enter = textInput("##new", newId_, ImGuiInputTextFlags_EnterReturnsTrue, "new item id");
    ImGui::SameLine();
    if ((ImGui::Button("Add") || enter) && !newId_.empty())
    {
        problem_ = itemIdProblem(table_, newId_);
        if (problem_.empty())
        {
            table_.items.emplace_back().id = newId_;
            selected_ = int(table_.items.size()) - 1;
            newId_.clear();
            changed = true;
        }
    }
    if (!problem_.empty())
        problemLine(problem_);

    if (selected_ >= 0 && selected_ < int(table_.items.size()))
        drawDetails(table_.items[size_t(selected_)], changed);
    if (changed)
        save(log);
}

void ItemTableTab::drawDetails(ItemEntry &item, bool &changed)
{
    ImGui::Spacing();
    ImGui::SeparatorText(item.id.c_str());
    if (draftsOf_ != selected_)
    {
        tagsDraft_ = tagsText(item);
        dataDraft_ = dataText(item);
        draftsOf_ = selected_;
    }
    const float font = ImGui::GetFontSize();
    ImGui::TextUnformatted("Description");
    textInput("##description", item.description, 0, "shown to the player");
    changed |= ImGui::IsItemDeactivatedAfterEdit();

    ImGui::TextUnformatted("Tags");
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("Names the game's code checks (item.hasTag(\"key\")), separated by commas.");
    ImGui::SetNextItemWidth(font * 24);
    textInput("##tags", tagsDraft_, 0, "key, quest");
    if (ImGui::IsItemDeactivatedAfterEdit())
    {
        std::vector<std::string> tags;
        problem_ = readTags(tagsDraft_, tags);
        if (problem_.empty())
        {
            item.tags = tags;
            changed = true;
        }
    }

    ImGui::TextUnformatted("Data");
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("Named whole numbers for the game's rules (item.value(\"price\")), separated by commas.");
    ImGui::SetNextItemWidth(font * 24);
    textInput("##data", dataDraft_, 0, "price=30, heal=20");
    if (ImGui::IsItemDeactivatedAfterEdit())
    {
        std::vector<std::pair<std::string, int32_t>> data;
        problem_ = readData(dataDraft_, data);
        if (problem_.empty())
        {
            item.data = data;
            changed = true;
        }
    }
}

void ItemTableTab::save(OutputLog &log)
{
    const std::string path = folder_ + "/items.json";
    const std::string text = writeItemTableFile(table_);
    ItemTableFile check;
    std::vector<std::string> errors;
    if (!readItemTableFile(text, check, errors))
    {
        problem_ = errors.front();
        return;
    }
    if (table_.items.empty() && !std::filesystem::exists(utf8Path(path)))
        return; // nothing to write, no file to change
    std::ofstream out(utf8Path(path), std::ios::binary);
    out << text;
    if (!out)
        log.error("Couldn't write " + path);
    else
        log.info("Saved items.json (the game gets it at its next build)");
}
