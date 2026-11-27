#include "editor/panels/docs_panel.h"

#include "editor/app/editor_icons.h"
#include "editor/app/text_input.h"
#include "editor/panels/panel_focus.h"
#include "duality/platform/pc/monitor/monitor_style.h"

#include <algorithm>
#include <cctype>

namespace {

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

// Types and the walkthrough that explains them; a type without one uses its base's.
struct Walkthrough
{
    const char *type, *page;
};
constexpr Walkthrough WALKTHROUGHS[] = {
    {"Node", "scenes.html"},          {"CollisionObject2D", "physics.html"}, {"RayCast2D", "physics.html"},
    {"TileMapLayer", "tilemaps.html"}, {"Camera2D", "tilemaps.html"},       {"Parallax2D", "tilemaps.html"},
    {"Label", "text.html"},            {"Keyboard", "keyboard.html"},       {"AudioStreamPlayer", "sound.html"},
    {"Sprite2D", "art.html"},          {"Background2D", "art.html"},        {"Node2D", "ds-video.html"},
};

std::string valueText(const nlohmann::ordered_json &v)
{
    if (v.is_null())
        return "";
    if (v.is_string())
        return "\"" + v.get<std::string>() + "\"";
    return v.dump();
}

void members(const char *heading, const std::vector<CatalogMember> &list, bool properties)
{
    if (list.empty())
        return;
    ImGui::Spacing();
    ImGui::SeparatorText(heading);
    if (!ImGui::BeginTable(heading, properties ? 3 : 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
        return;
    for (const CatalogMember &m : list)
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextColored(colour(monitor_style::BOTTOM), "%s", m.name.c_str());
        ImGui::TextColored(colour(monitor_style::MUTED), "%s", (m.enumName.empty() ? m.type : m.enumName).c_str());
        if (properties)
        {
            ImGui::TableNextColumn();
            ImGui::TextColored(colour(monitor_style::FAINT), "%s", valueText(m.defaultValue).c_str());
        }
        ImGui::TableNextColumn();
        ImGui::TextWrapped("%s", m.summary.empty() ? "(no doc yet)" : m.summary.c_str());
        if (!m.details.empty())
        {
            ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::MUTED));
            ImGui::TextWrapped("%s", m.details.c_str());
            ImGui::PopStyleColor();
        }
    }
    ImGui::EndTable();
}

} // namespace

std::string walkthroughFor(const TypeCatalog &catalog, const std::string &type)
{
    std::vector<const CatalogType *> chain = catalog.chain(type);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it)
        for (const Walkthrough &w : WALKTHROUGHS)
            if ((*it)->name == w.type)
                return w.page;
    return "";
}

void DocsPanel::show(const std::string &type)
{
    open_ = true;
    focus_ = true;
    if (!type.empty())
        page_ = type;
}

std::optional<std::string> DocsPanel::draw(const TypeCatalog &catalog)
{
    walkthrough_.reset();
    if (!open_)
        return std::nullopt;
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowSize({std::min(ImGui::GetFontSize() * 60, vp->WorkSize.x * 0.9f),
                              std::min(ImGui::GetFontSize() * 40, vp->WorkSize.y * 0.85f)},
                             ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos({vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f},
                            ImGuiCond_FirstUseEver, {0.5f, 0.5f});
    if (focus_)
    {
        ImGui::SetNextWindowFocus();
        focus_ = false;
    }
    if (ImGui::Begin(WINDOW_ID, &open_))
    {
        // The types, as a tree by base class, filtered.
        ImGui::BeginChild("##types", {ImGui::GetFontSize() * 14, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
        ImGui::SetNextItemWidth(-1);
        textInput("##filter", filter_, 0, "Filter types");
        if (filter_.empty())
            drawTree(catalog, "Node");
        else
            for (const CatalogType &t : catalog.types())
                if (lower(t.name).find(lower(filter_)) != std::string::npos &&
                    ImGui::Selectable(t.name.c_str(), t.name == page_))
                    page_ = t.name;
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("##page");
        drawPage(catalog);
        ImGui::EndChild();
    }
    outlineFocusedPanel();
    ImGui::End();
    return walkthrough_;
}

void DocsPanel::drawTree(const TypeCatalog &catalog, const std::string &type)
{
    const CatalogType *t = catalog.find(type);
    if (!t)
        return;
    const std::vector<const CatalogType *> children = catalog.childrenOf(type);
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
    if (children.empty())
        flags |= ImGuiTreeNodeFlags_Leaf;
    if (type == page_)
        flags |= ImGuiTreeNodeFlags_Selected;
    // The chosen page's bases stay open, so it can be seen.
    const std::vector<const CatalogType *> chain = catalog.chain(page_);
    if (std::any_of(chain.begin(), chain.end(), [&](const CatalogType *c) { return c->name == type; }) && type != page_)
        ImGui::SetNextItemOpen(true, ImGuiCond_Appearing);
    const std::string label = t->game ? type + "  #" : type;
    const bool open = ImGui::TreeNodeEx(type.c_str(), flags, "%s", label.c_str());
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
        page_ = type;
    if (open)
    {
        for (const CatalogType *c : children)
            drawTree(catalog, c->name);
        ImGui::TreePop();
    }
}

void DocsPanel::drawPage(const TypeCatalog &catalog)
{
    const CatalogType *t = catalog.find(page_);
    if (!t)
    {
        ImGui::TextDisabled("No type %s.", page_.c_str());
        return;
    }
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.3f);
    ImGui::TextUnformatted(t->name.c_str());
    ImGui::PopFont();
    if (t->game)
    {
        ImGui::SameLine();
        ImGui::TextColored(colour(monitor_style::MUTED), "the game's (%s)", t->file.c_str());
    }

    // Inherits: links up the chain.
    std::vector<const CatalogType *> chain = catalog.chain(page_);
    if (chain.size() > 1)
    {
        ImGui::TextColored(colour(monitor_style::MUTED), "Inherits:");
        for (auto it = chain.rbegin() + 1; it != chain.rend(); ++it)
        {
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::BOTTOM));
            if (ImGui::SmallButton((*it)->name.c_str()))
                page_ = (*it)->name;
            ImGui::PopStyleColor();
        }
    }
    const std::vector<const CatalogType *> children = catalog.childrenOf(page_);
    if (!children.empty())
    {
        ImGui::TextColored(colour(monitor_style::MUTED), "Inherited by:");
        for (const CatalogType *c : children)
        {
            ImGui::SameLine();
            if (ImGui::SmallButton(c->name.c_str()))
                page_ = c->name;
        }
    }
    ImGui::Spacing();
    ImGui::TextWrapped("%s", t->summary.empty() ? "(no doc yet)" : t->summary.c_str());
    if (!t->details.empty())
    {
        ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::MUTED));
        ImGui::TextWrapped("%s", t->details.c_str());
        ImGui::PopStyleColor();
    }
    if (const std::string page = walkthroughFor(catalog, page_); !page.empty())
    {
        ImGui::Spacing();
        if (ImGui::Button(("Walkthrough: " + page).c_str()))
            walkthrough_ = page;
    }
    // A page's own members; its bases' are on their pages (the links above).
    std::vector<CatalogMember> properties = t->properties;
    members("Properties", properties, true);
    members("Signals", t->signals, false);
    members("Methods", t->methods, false);
}
