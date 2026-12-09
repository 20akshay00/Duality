#include "editor/panels/docs_panel.h"

#include "editor/widgets/editor_icons.h"
#include "editor/widgets/text_input.h"
#include "editor/widgets/panel_focus.h"
#include "editor/widgets/toolbar_help.h"
#include "duality/pc_tools/monitor/monitor_style.h"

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
    {"Node3D", "3d.html"},
};

std::string valueText(const nlohmann::ordered_json &v)
{
    if (v.is_null())
        return "";
    if (v.is_string())
        return "\"" + v.get<std::string>() + "\"";
    return v.dump();
}

// An example as a code block: its lines unwrapped, on a framed, darker box the width of
// the column (or of its longest line).
void codeBlock(const std::string &block)
{
    std::string code; // without the four spaces that mark each line as an example
    for (size_t at = 0; at < block.size();)
    {
        size_t end = block.find('\n', at);
        if (end == std::string::npos)
            end = block.size();
        const size_t from = std::min(at + 4, end);
        code += block.substr(from, end - from);
        if (end < block.size())
            code += '\n';
        at = end + 1;
    }
    const ImGuiStyle &style = ImGui::GetStyle();
    const ImVec2 pad = style.FramePadding, size = ImGui::CalcTextSize(code.c_str());
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const ImVec2 corner(at.x + std::max(ImGui::GetContentRegionAvail().x, size.x + 2 * pad.x),
                        at.y + size.y + 2 * pad.y);
    ImDrawList *draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, corner, monitor_style::SUNK, style.FrameRounding);
    draw->AddRect(at, corner, monitor_style::LINE, style.FrameRounding);
    ImGui::SetCursorScreenPos(ImVec2(at.x + pad.x, at.y + pad.y));
    ImGui::TextColored(colour(monitor_style::INK), "%s", code.c_str());
    ImGui::SetCursorScreenPos(ImVec2(at.x, corner.y));
    ImGui::Dummy(ImVec2(0, 0)); // the box's height counts in the layout
}

// A doc's details: paragraphs wrap; an example (a block whose lines start with four
// spaces, doc_extractor's joinDoc) is a code block.
void details(const std::string &text)
{
    for (size_t at = 0; at < text.size();)
    {
        size_t end = text.find("\n\n", at);
        if (end == std::string::npos)
            end = text.size();
        const std::string block = text.substr(at, end - at);
        if (block.rfind("    ", 0) == 0)
            codeBlock(block);
        else
        {
            ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::MUTED));
            ImGui::TextWrapped("%s", block.c_str());
            ImGui::PopStyleColor();
        }
        at = end + 2;
    }
}

void docText(const std::string &summary, const std::string &detailText)
{
    ImGui::TextWrapped("%s", summary.empty() ? "(no doc yet)" : summary.c_str());
    details(detailText);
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
        if (!m.signature.empty())
            ImGui::SetItemTooltip("%s", m.signature.c_str());
        ImGui::TextColored(colour(monitor_style::MUTED), "%s", (m.enumName.empty() ? m.type : m.enumName).c_str());
        if (properties)
        {
            ImGui::TableNextColumn();
            ImGui::TextColored(colour(monitor_style::FAINT), "%s", valueText(m.defaultValue).c_str());
        }
        ImGui::TableNextColumn();
        docText(m.summary, m.details);
        if (!m.setter.empty())
            ImGui::TextColored(colour(monitor_style::FAINT), "set with %s()", m.setter.c_str());
    }
    ImGui::EndTable();
}

// `member` is declared in the class entry `owner` (KinematicCollision2D::normal).
bool memberOf(const CatalogCode &member, const CatalogCode &owner)
{
    return owner.kind == "class" && &member != &owner && member.qualified.rfind(owner.qualified + "::", 0) == 0;
}

bool hasOwnerIn(const CatalogCode &c, const std::vector<CatalogCode> &all)
{
    for (const CatalogCode &o : all)
        if (memberOf(c, o))
            return true;
    return false;
}

// A declaration as written, its doc below it; an enum's values; a class's members after it.
void codeEntry(const CatalogCode &c, const std::vector<CatalogCode> &all)
{
    ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::BOTTOM));
    ImGui::TextWrapped("%s", (c.signature.empty() ? c.name : c.signature).c_str());
    ImGui::PopStyleColor();
    ImGui::Indent();
    docText(c.summary, c.details);
    for (const auto &[value, summary] : c.values)
    {
        ImGui::TextColored(colour(monitor_style::BOTTOM), "%s", value.c_str());
        if (!summary.empty())
        {
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::MUTED));
            ImGui::TextWrapped("%s", summary.c_str());
            ImGui::PopStyleColor();
        }
    }
    ImGui::Unindent();
    ImGui::Spacing();
    if (c.kind == "class")
    {
        ImGui::Indent();
        for (const CatalogCode &m : all)
            if (memberOf(m, c))
                codeEntry(m, {}); // its own members aren't grouped again
        ImGui::Unindent();
    }
}

// Declarations under a heading; members of a class entry in `all` are drawn under it.
void codeEntries(const char *heading, const std::vector<const CatalogCode *> &list, const std::vector<CatalogCode> &all)
{
    std::vector<const CatalogCode *> shown;
    for (const CatalogCode *c : list)
        if (!hasOwnerIn(*c, all))
            shown.push_back(c);
    if (shown.empty())
        return;
    ImGui::Spacing();
    ImGui::SeparatorText(heading);
    for (const CatalogCode *c : shown)
        codeEntry(*c, all);
}

template <class Keep> std::vector<const CatalogCode *> select(const std::vector<CatalogCode> &list, Keep keep)
{
    std::vector<const CatalogCode *> out;
    for (const CatalogCode &c : list)
        if (keep(c))
            out.push_back(&c);
    return out;
}

bool matches(const std::string &name, const std::string &filterLower)
{
    return lower(name).find(filterLower) != std::string::npos;
}

bool anyMatches(const std::vector<CatalogCode> &list, const std::string &filterLower)
{
    return std::any_of(list.begin(), list.end(), [&](const CatalogCode &c) { return matches(c.name, filterLower); });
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
    {
        page_ = type;
        kind_ = PageKind::Type;
    }
}

std::optional<std::string> DocsPanel::draw(const TypeCatalog &catalog, ImGuiID centralNode)
{
    walkthrough_.reset();
    if (!open_)
        return std::nullopt;
    // Each time it opens: a tab beside the scenes (dragged elsewhere, it stays there while open).
    ImGui::SetNextWindowDockID(centralNode, ImGuiCond_Appearing);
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
        textInput("##filter", filter_, 0, "Filter types and code");
        if (filter_.empty())
            drawTree(catalog, "Node");
        else
        {
            const std::string f = lower(filter_);
            for (const CatalogType &t : catalog.types())
                if ((matches(t.name, f) || anyMatches(t.code, f)) &&
                    ImGui::Selectable(t.name.c_str(), kind_ == PageKind::Type && t.name == page_))
                {
                    page_ = t.name;
                    kind_ = PageKind::Type;
                }
        }
        drawPages(catalog);
        drawEditorPages();
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("##page");
        if (kind_ == PageKind::Scripting)
            drawScriptingPage(catalog);
        else if (kind_ == PageKind::Toolbars)
            drawToolbarsPage();
        else
            drawTypePage(catalog);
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
    if (kind_ == PageKind::Type && type == page_)
        flags |= ImGuiTreeNodeFlags_Selected;
    // The chosen page's bases stay open, so it can be seen.
    const std::vector<const CatalogType *> chain = catalog.chain(kind_ == PageKind::Type ? page_ : "");
    if (std::any_of(chain.begin(), chain.end(), [&](const CatalogType *c) { return c->name == type; }) && type != page_)
        ImGui::SetNextItemOpen(true, ImGuiCond_Appearing);
    const std::string label = t->game ? type + "  #" : type;
    const bool open = ImGui::TreeNodeEx(type.c_str(), flags, "%s", label.c_str());
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
    {
        page_ = type;
        kind_ = PageKind::Type;
    }
    if (open)
    {
        for (const CatalogType *c : children)
            drawTree(catalog, c->name);
        ImGui::TreePop();
    }
}

void DocsPanel::drawPages(const TypeCatalog &catalog)
{
    ImGui::Spacing();
    ImGui::SeparatorText("Scripting");
    const std::string f = lower(filter_);
    bool any = false;
    for (const CatalogPage &p : catalog.pages())
    {
        if (!f.empty() && !matches(p.name, f) && !anyMatches(p.entries, f))
            continue;
        any = true;
        if (ImGui::Selectable(p.name.c_str(), kind_ == PageKind::Scripting && p.name == page_))
        {
            page_ = p.name;
            kind_ = PageKind::Scripting;
        }
    }
    if (!any)
        ImGui::TextDisabled(catalog.pages().empty() ? "(no pages yet)" : "(none match)");
}

void DocsPanel::showToolbarHelp(const std::string &helpId)
{
    open_ = true;
    focus_ = true;
    kind_ = PageKind::Toolbars;
    scrollToHelp_ = helpId;
}

void DocsPanel::drawEditorPages()
{
    const std::string f = lower(filter_);
    bool any = f.empty() || matches("Toolbars", f);
    for (const ToolbarHelpEntry &e : toolbarHelpEntries())
        any = any || matches(e.name, f) || matches(e.text, f);
    if (!any)
        return;
    ImGui::Spacing();
    ImGui::SeparatorText("Editor");
    if (ImGui::Selectable("Toolbars", kind_ == PageKind::Toolbars))
        kind_ = PageKind::Toolbars;
}

// Every toolbar control's help, bar by bar: the name, its shortcut, the whole text.
void DocsPanel::drawToolbarsPage()
{
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.3f);
    ImGui::TextUnformatted("Toolbars");
    ImGui::PopFont();
    const char *bar = "";
    for (const ToolbarHelpEntry &e : toolbarHelpEntries())
    {
        if (std::string_view(bar) != e.bar)
        {
            bar = e.bar;
            ImGui::Spacing();
            ImGui::SeparatorText(bar);
        }
        ImGui::TextColored(colour(monitor_style::INK), "%s", e.name);
        if (scrollToHelp_ == e.id)
        {
            ImGui::SetScrollHereY(0.0f);
            scrollToHelp_.clear();
        }
        if (*e.shortcut)
        {
            ImGui::SameLine();
            ImGui::TextColored(colour(monitor_style::MUTED), "%s", e.shortcut);
        }
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(e.text);
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
    }
}

void DocsPanel::drawScriptingPage(const TypeCatalog &catalog)
{
    const CatalogPage *p = catalog.findPage(page_);
    if (!p)
    {
        ImGui::TextDisabled("No page %s.", page_.c_str());
        return;
    }
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.3f);
    ImGui::TextUnformatted(p->name.c_str());
    ImGui::PopFont();
    if (!p->file.empty())
    {
        ImGui::SameLine();
        ImGui::TextColored(colour(monitor_style::MUTED), "%s", p->file.c_str());
    }
    ImGui::Spacing();
    docText(p->summary, p->details);
    auto ofKind = [](std::vector<std::string> kinds) {
        return [kinds](const CatalogCode &c) { return std::find(kinds.begin(), kinds.end(), c.kind) != kinds.end(); };
    };
    codeEntries("Types", select(p->entries, ofKind({"class", "enum", "alias"})), p->entries);
    codeEntries("Functions", select(p->entries, ofKind({"function"})), p->entries);
    codeEntries("Variables and constants", select(p->entries, ofKind({"variable", "value"})), p->entries);
}

void DocsPanel::drawTypePage(const TypeCatalog &catalog)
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
    docText(t->summary, t->details);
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
    // What only code uses: the virtual members a script overrides, then the rest.
    codeEntries("Override", select(t->code, [](const CatalogCode &c) { return c.isVirtual; }), t->code);
    codeEntries("Code", select(t->code, [](const CatalogCode &c) { return !c.isVirtual; }), t->code);
}
