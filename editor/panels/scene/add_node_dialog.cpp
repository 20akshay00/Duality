#include "editor/panels/scene/add_node_dialog.h"

#include "editor/widgets/text_input.h"
#include "duality/pc_tools/monitor/monitor_style.h"

#include "imgui.h"
#include "editor/widgets/list_keys.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace {

constexpr int MAX_RECENT = 5;

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

bool matches(const std::string &name, const std::string &filter)
{
    const std::string haystack = lower(name);
    std::istringstream words(lower(filter));
    std::string word;
    while (words >> word)
        if (haystack.find(word) == std::string::npos)
            return false;
    return true;
}

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

} // namespace

void AddNodeDialog::open(Purpose purpose)
{
    purpose_ = purpose;
    opening_ = true;
}

void AddNodeDialog::addTree(const TypeCatalog &catalog, const std::string &base, int depth, std::vector<Row> &out) const
{
    for (const CatalogType *t : catalog.childrenOf(base))
    {
        out.push_back({t, depth});
        addTree(catalog, t->name, depth + 1, out);
    }
}

std::vector<AddNodeDialog::Row> AddNodeDialog::rows(const TypeCatalog &catalog) const
{
    std::vector<Row> out;
    if (!filter_.empty())
    {
        for (const CatalogType &t : catalog.types())
            if (t.constructible && matches(t.name, filter_))
                out.push_back({&t, 0});
        // The name itself first, then names starting with it, then the rest (each by name).
        const std::string f = lower(filter_);
        auto rank = [&](const Row &r) {
            const std::string n = lower(r.type->name);
            return n == f ? 0 : n.rfind(f, 0) == 0 ? 1 : 2;
        };
        std::stable_sort(out.begin(), out.end(), [&](const Row &a, const Row &b) { return rank(a) < rank(b); });
        return out;
    }
    if (const CatalogType *node = catalog.find("Node"))
    {
        out.push_back({node, 0});
        addTree(catalog, "Node", 1, out);
    }
    return out;
}

std::optional<AddNodeChoice> AddNodeDialog::draw(const TypeCatalog &catalog,
                                                 const std::function<std::string(const std::string &)> &nameProblem)
{
    const char *POPUP = "Choose a node type";
    if (opening_)
    {
        filter_.clear();
        sceneName_.clear();
        highlighted_ = recent_.empty() ? "Node2D" : recent_.front();
        ImGui::OpenPopup(POPUP);
        opening_ = false;
    }
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos({vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.12f},
                            ImGuiCond_Always, {0.5f, 0.0f});
    ImGui::SetNextWindowSize({std::min(ImGui::GetFontSize() * 69, vp->WorkSize.x * 0.85f), std::min(ImGui::GetFontSize() * 48, vp->WorkSize.y * 0.75f)});
    if (!ImGui::BeginPopupModal(POPUP, nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize))
        return std::nullopt;
    claimListKeys();

    const bool newScene = purpose_ == Purpose::NewScene;
    const bool changeType = purpose_ == Purpose::ChangeType;
    const bool reparent = purpose_ == Purpose::ReparentToNew;
    ImGui::TextUnformatted(newScene     ? "New scene: its name, and its root's type"
                           : changeType ? "Change the node's type (its property values stay)"
                           : reparent   ? "Reparent to a new node"
                                        : "Add a child node");
    if (newScene)
    {
        if (ImGui::IsWindowAppearing())
            ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(-1);
        textInput("##scene", sceneName_, 0, "Scene name (letters, digits and _)");
    }

    // The search field, and the rows it leaves.
    if (!newScene && ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    textInput("##filter", filter_, ImGuiInputTextFlags_AutoSelectAll, "Search types");
    std::vector<Row> shown = rows(catalog);
    std::vector<const CatalogType *> choices; // the rows that can be chosen, in order
    if (filter_.empty())
        for (const std::string &r : recent_)
            if (const CatalogType *t = catalog.find(r))
                choices.push_back(t);
    for (const Row &r : shown)
        if (r.type->constructible)
            choices.push_back(r.type);
    if (filter_.size() && !choices.empty() &&
        std::none_of(choices.begin(), choices.end(), [&](const CatalogType *t) { return t->name == highlighted_; }))
        highlighted_ = choices.front()->name;
    auto at = std::find_if(choices.begin(), choices.end(), [&](const CatalogType *t) { return t->name == highlighted_; });
    int index = at == choices.end() ? 0 : int(at - choices.begin());
    bool moved = false;
    if (!choices.empty() && ImGui::IsKeyPressed(ImGuiKey_DownArrow))
    {
        index = (index + 1) % int(choices.size());
        moved = true;
    }
    if (!choices.empty() && ImGui::IsKeyPressed(ImGuiKey_UpArrow))
    {
        index = (index + int(choices.size()) - 1) % int(choices.size());
        moved = true;
    }
    if (!choices.empty())
        highlighted_ = choices[size_t(index)]->name;

    std::optional<std::string> chosen;
    if ((ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) && !choices.empty())
        chosen = highlighted_;

    // The list on the left, the doc on the right.
    const float footer = ImGui::GetFrameHeightWithSpacing() + 6;
    ImGui::BeginChild("types", {ImGui::GetContentRegionAvail().x * 0.45f, -footer}, ImGuiChildFlags_Borders);
    auto row = [&](const CatalogType &t, int depth, const char *id) {
        ImGui::PushID(id);
        ImGui::PushID(t.name.c_str());
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + float(depth) * ImGui::GetFontSize());
        if (!t.constructible)
            ImGui::TextColored(colour(monitor_style::FAINT), "%s", t.name.c_str());
        else
        {
            const std::string label = t.game ? t.name + "  #" : t.name;
            if (ImGui::Selectable(label.c_str(), t.name == highlighted_, ImGuiSelectableFlags_AllowDoubleClick))
            {
                highlighted_ = t.name;
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                    chosen = t.name;
            }
            if (t.name == highlighted_ && moved)
                ImGui::SetScrollHereY();
        }
        ImGui::PopID();
        ImGui::PopID();
    };
    if (filter_.empty() && !recent_.empty())
    {
        ImGui::TextColored(colour(monitor_style::MUTED), "Recent");
        for (const std::string &r : recent_)
            if (const CatalogType *t = catalog.find(r))
                row(*t, 1, "recent");
        ImGui::Separator();
    }
    for (const Row &r : shown)
        row(*r.type, r.depth, "all");
    if (shown.empty())
        ImGui::TextColored(colour(monitor_style::MUTED), "No type matches");
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("doc", {0, -footer}, ImGuiChildFlags_Borders);
    if (const CatalogType *t = catalog.find(highlighted_))
    {
        ImGui::TextUnformatted(t->name.c_str());
        ImGui::TextColored(colour(monitor_style::BOTTOM), "%s%s", t->base.empty() ? "" : t->base.c_str(),
                           t->game ? "   (the game's type)" : "");
        ImGui::Spacing();
        ImGui::TextWrapped("%s", t->summary.empty() ? "No description." : t->summary.c_str());
        if (!t->details.empty())
        {
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::MUTED));
            ImGui::TextWrapped("%s", t->details.c_str());
            ImGui::PopStyleColor();
        }
    }
    ImGui::EndChild();

    // The buttons; a new scene's name must be usable.
    const std::string problem = newScene ? nameProblem(sceneName_) : "";
    ImGui::BeginDisabled(choices.empty() || !problem.empty());
    if (ImGui::Button(newScene ? "Create" : changeType ? "Change" : reparent ? "Reparent" : "Add"))
        chosen = highlighted_;
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool cancel = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape);
    if (!problem.empty() && !sceneName_.empty())
    {
        ImGui::SameLine();
        ImGui::TextColored(colour(monitor_style::WARN), "%s", problem.c_str());
    }
    if (chosen && !problem.empty())
        chosen.reset();

    std::optional<AddNodeChoice> result;
    if (chosen)
    {
        result = AddNodeChoice{*chosen, newScene ? sceneName_ : "", changeType, reparent};
        recent_.erase(std::remove(recent_.begin(), recent_.end(), *chosen), recent_.end());
        recent_.insert(recent_.begin(), *chosen);
        if (recent_.size() > size_t(MAX_RECENT))
            recent_.resize(size_t(MAX_RECENT));
    }
    if (result || cancel)
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return result;
}
