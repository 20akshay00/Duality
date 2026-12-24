#include "editor/panels/docs_panel.h"

#include "editor/widgets/editor_icons.h"
#include "editor/widgets/editor_metrics.h"
#include "editor/widgets/text_input.h"
#include "editor/widgets/panel_focus.h"
#include "editor/widgets/toolbar_help.h"

#include <algorithm>
#include <cctype>
#include <cfloat>

namespace {

namespace em = editor_metrics;
namespace ms = monitor_style;

// The page is one reading column: text wraps at about 75 characters, however wide the panel.
constexpr float COLUMN_EMS = 38.0f;
constexpr float LEADING = 1.4f; // a wrapped paragraph's line height, in font sizes

// Set at the top of DocsPanel::draw, for the helpers below: the editor's fonts, and the column's
// right edge (screen x; FLT_MAX in the sidebar).
ms::Fonts g_fonts;
float g_right = FLT_MAX;

ImFont *fontOr(ImFont *f) { return f ? f : ImGui::GetFont(); }
float base() { return ImGui::GetStyle().FontSizeBase; }
// Sizes for drawing text by hand (drawRuns, code blocks): the body font as drawn, with the display and UI
// scale in it. PushFont takes base() sizes and scales them itself.
float px() { return ImGui::GetFontSize(); }

// Where text at the cursor wraps: the column's edge, or the table cell's if that's nearer.
float rightEdge() { return std::min(g_right, ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x); }

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

std::string upper(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::toupper(c)); });
    return s;
}

// A header's file, without the machine's folders: "duality/core/debug.h", "source/player.h".
std::string shortPath(std::string p)
{
    std::replace(p.begin(), p.end(), '\\', '/');
    if (const size_t source = p.rfind("/source/"); source != std::string::npos)
        return p.substr(source + 1);
    if (const size_t engine = p.rfind("/duality/"); engine != std::string::npos)
        return p.substr(engine + 1);
    return p;
}

// Types and the walkthrough that explains them; a type without one uses its base's.
struct Walkthrough
{
    const char *type, *page;
};
constexpr Walkthrough WALKTHROUGHS[] = {
    {"Node", "scenes.html"},          {"CollisionObject2D", "physics.html"}, {"RayCast2D", "physics.html"},
    {"ShapeCast2D", "physics.html"},
    {"TileMapLayer", "tilemaps.html"}, {"Camera2D", "tilemaps.html"},       {"Parallax2D", "tilemaps.html"},
    {"Label", "text.html"},            {"Keyboard", "keyboard.html"},       {"AudioStreamPlayer", "sound.html"},
    {"AudioStreamPlayer2D", "sound.html"}, {"AudioStreamPlayer3D", "sound.html"},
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

// A piece of a wrapped line: prose breaks at its spaces; inline code (a chip) never breaks.
struct TextRun
{
    std::string text;
    ImFont *font;
    ImU32 colour;
    bool chip = false; // inline code: mono on a raised box
};

// Lays the runs out word by word up to rightEdge(), mixing fonts on a line (ImGui's own wrapped
// text can't), then reserves their height in the layout.
void drawRuns(const std::vector<TextRun> &runs, float size)
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float right = rightEdge(), line = std::round(size * LEADING), pad = em::docsChipPadding();
    ImDrawList *draw = ImGui::GetWindowDrawList();
    float x = start.x, y = start.y;
    bool lineEmpty = true, spaceBefore = false;
    auto place = [&](const TextRun &r, const char *b, const char *e) {
        ImFont *f = fontOr(r.font);
        const float space = spaceBefore && !lineEmpty ? fontOr(g_fonts.sans)->CalcTextSizeA(size, FLT_MAX, 0, " ").x : 0;
        const float width = f->CalcTextSizeA(size, FLT_MAX, 0, b, e).x + (r.chip ? 2 * pad : 0);
        if (!lineEmpty && x + space + width > right)
        {
            x = start.x;
            y += line;
        }
        else
            x += space;
        const float top = y + std::floor((line - size) / 2);
        if (r.chip)
            draw->AddRectFilled({x, top - 1}, {x + width, top + size + 1}, ms::RAISED, em::scaled(3));
        draw->AddText(f, size, {x + (r.chip ? pad : 0), top}, r.colour, b, e);
        x += width;
        lineEmpty = spaceBefore = false;
    };
    for (const TextRun &r : runs)
    {
        if (r.chip)
        {
            place(r, r.text.data(), r.text.data() + r.text.size());
            continue;
        }
        const char *p = r.text.data(), *end = p + r.text.size();
        while (p < end)
        {
            if (*p == ' ' || *p == '\n')
            {
                spaceBefore = true;
                ++p;
                continue;
            }
            const char *word = p;
            while (p < end && *p != ' ' && *p != '\n')
                ++p;
            place(r, word, p);
        }
    }
    if (lineEmpty)
        return;
    ImGui::SetCursorScreenPos(start);
    ImGui::Dummy({0, y + line - start.y});
}

// Prose with `inline code`: the backticks become chips.
void paragraph(const std::string &text, ImU32 colour, float scale = 1.0f)
{
    std::vector<TextRun> runs;
    bool code = false;
    for (size_t at = 0; at < text.size();)
    {
        size_t tick = text.find('`', at);
        if (tick == std::string::npos)
            tick = text.size();
        if (tick > at)
            runs.push_back(code ? TextRun{text.substr(at, tick - at), g_fonts.mono, ms::INK, true}
                                : TextRun{text.substr(at, tick - at), g_fonts.sans, colour});
        code = !code;
        at = tick + 1;
    }
    drawRuns(runs, px() * scale);
}

// An example as a code block: mono on the sunk box, the column's width, wrapping inside it.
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
    ImGui::Dummy({0, em::docsParagraphGap()});
    ImFont *mono = fontOr(g_fonts.mono);
    const float size = px() * 0.95f;
    const ImVec2 pad = em::scaled(12, 8), at = ImGui::GetCursorScreenPos();
    const float width = rightEdge() - at.x;
    const ImVec2 text = mono->CalcTextSizeA(size, FLT_MAX, width - 2 * pad.x, code.c_str());
    const ImVec2 corner(at.x + width, at.y + text.y + 2 * pad.y);
    ImDrawList *draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, corner, ms::SUNK, em::scaled(4));
    draw->AddRect(at, corner, ms::LINE, em::scaled(4));
    draw->AddText(mono, size, {at.x + pad.x, at.y + pad.y}, ms::INK, code.c_str(), nullptr, width - 2 * pad.x);
    ImGui::Dummy({0, corner.y - at.y});
    ImGui::Dummy({0, em::docsParagraphGap()});
}

// A doc's details: paragraphs wrap; an example (a block whose lines start with four
// spaces, doc_extractor's joinDoc) is a code block.
void details(const std::string &text, ImU32 colour)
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
            ImGui::Dummy({0, em::docsParagraphGap()});
            paragraph(block, colour);
        }
        at = end + 2;
    }
}

// A member's doc: the summary in ink, the details as quieter side notes.
void docText(const std::string &summary, const std::string &detailText)
{
    if (summary.empty())
        paragraph("(no doc yet)", ms::FAINT);
    else
        paragraph(summary, ms::INK);
    details(detailText, ms::MUTED);
}

// A page's title, and the muted mono line under it (its file; its bases).
void pageTitle(const std::string &name)
{
    ImGui::PushFont(g_fonts.sansBold, base() * 1.6f);
    ImGui::TextUnformatted(name.c_str());
    ImGui::PopFont();
}

void pageSummary(const std::string &summary, const std::string &detailText)
{
    ImGui::Dummy({0, em::docsParagraphGap()});
    paragraph(summary.empty() ? "(no doc yet)" : summary, summary.empty() ? ms::FAINT : ms::INK, 1.1f);
    details(detailText, ms::INK);
}

// A section: room above, a rule the column's width, the name in small muted capitals.
void section(const char *name, float above)
{
    ImGui::Dummy({0, above});
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(at, {rightEdge(), at.y}, ms::LINE);
    ImGui::Dummy({0, em::scaled(4)});
    ImGui::PushFont(g_fonts.sansBold, base() * 0.8f);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ms::MUTED), "%s", upper(name).c_str());
    ImGui::PopFont();
    ImGui::Dummy({0, em::scaled(4)});
}

// A type name as a link: mono, the bottom screen's colour, underlined under the mouse.
bool typeLink(const std::string &name)
{
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ms::BOTTOM), "%s", name.c_str());
    const bool hovered = ImGui::IsItemHovered();
    if (hovered)
    {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddLine({lo.x, hi.y}, hi, ms::BOTTOM);
    }
    return hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
}

// "Inherits  Node2D < Node": a label and links, wrapping at the column; the clicked one's name.
std::string linkRow(const char *label, const std::vector<std::string> &names, const char *between)
{
    std::string clicked;
    ImGui::PushFont(g_fonts.mono, base() * 0.9f);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ms::FAINT), "%s", label);
    for (size_t i = 0; i < names.size(); ++i)
    {
        const std::string next = names[i] + (i + 1 < names.size() ? between : "");
        const float width = ImGui::CalcTextSize(next.c_str()).x;
        if (ImGui::GetItemRectMax().x + em::betweenGroups() + width <= rightEdge())
            ImGui::SameLine(0, i == 0 ? em::betweenGroups() : 0);
        if (typeLink(names[i]))
            clicked = names[i];
        if (i + 1 < names.size())
        {
            ImGui::SameLine(0, 0);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ms::FAINT), "%s", between);
        }
    }
    ImGui::PopFont();
    return clicked;
}

void members(const char *heading, const std::vector<CatalogMember> &list, bool properties)
{
    if (list.empty())
        return;
    section(heading, em::docsSectionGap());
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, em::docsCellPadding());
    const float width = rightEdge() - ImGui::GetCursorScreenPos().x;
    if (ImGui::BeginTable(heading, properties ? 3 : 2, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp,
                          {width, 0}))
    {
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        if (properties)
            ImGui::TableSetupColumn("default", ImGuiTableColumnFlags_WidthStretch, 0.6f);
        ImGui::TableSetupColumn("doc", ImGuiTableColumnFlags_WidthStretch, 2.6f);
        for (const CatalogMember &m : list)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::PushFont(g_fonts.mono, 0.0f);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ms::BOTTOM), "%s", m.name.c_str());
            ImGui::PopFont();
            if (!m.signature.empty())
                ImGui::SetItemTooltip("%s", m.signature.c_str());
            ImGui::PushFont(g_fonts.mono, base() * 0.85f);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ms::FAINT), "%s",
                               (m.enumName.empty() ? m.type : m.enumName).c_str());
            ImGui::PopFont();
            if (properties)
            {
                ImGui::TableNextColumn();
                if (const std::string v = valueText(m.defaultValue); !v.empty())
                    drawRuns({{v, g_fonts.mono, ms::INK, true}}, px() * 0.9f);
            }
            ImGui::TableNextColumn();
            docText(m.summary, m.details);
            if (!m.setter.empty())
                paragraph("Set with `" + m.setter + "()`.", ms::FAINT);
        }
        ImGui::EndTable();
    }
    ImGui::PopStyleVar();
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

// A declaration as written, in mono: its name in the bottom screen's colour, the rest in ink.
void declaration(const CatalogCode &c)
{
    const std::string s = c.signature.empty() ? c.name : c.signature;
    size_t at = s.find(c.name + "(");
    if (at == std::string::npos)
        at = s.find(c.name);
    std::vector<TextRun> runs;
    if (at == std::string::npos)
        runs.push_back({s, g_fonts.mono, ms::INK});
    else
    {
        if (at > 0)
            runs.push_back({s.substr(0, at), g_fonts.mono, ms::MUTED});
        runs.push_back({c.name, g_fonts.mono, ms::BOTTOM});
        runs.push_back({s.substr(at + c.name.size()), g_fonts.mono, ms::INK});
    }
    drawRuns(runs, px());
}

// A declaration, its doc below it; an enum's values; a class's members after it, indented.
void codeEntry(const CatalogCode &c, const std::vector<CatalogCode> &all)
{
    declaration(c);
    docText(c.summary, c.details);
    if (!c.values.empty())
        ImGui::Dummy({0, em::docsParagraphGap()});
    for (const auto &[value, summary] : c.values)
        drawRuns({{value, g_fonts.mono, ms::BOTTOM, true}, {" " + summary, g_fonts.sans, ms::MUTED}}, px());
    ImGui::Dummy({0, em::docsEntryGap()});
    if (c.kind == "class")
    {
        ImGui::Indent(em::docsIndent());
        for (const CatalogCode &m : all)
            if (memberOf(m, c))
                codeEntry(m, {}); // its own members aren't grouped again
        ImGui::Unindent(em::docsIndent());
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
    section(heading, em::docsSectionGap());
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

std::optional<std::string> DocsPanel::draw(const TypeCatalog &catalog, ImGuiID centralNode, const ms::Fonts &fonts)
{
    walkthrough_.reset();
    if (!open_)
        return std::nullopt;
    g_fonts = fonts;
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
        g_right = FLT_MAX;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, em::docsSidebarPadding());
        ImGui::BeginChild("##types", {ImGui::GetFontSize() * 14, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
        ImGui::PopStyleVar();
        ImGui::SetNextItemWidth(-1);
        textInput("##filter", filter_, 0, "Filter types and code");
        section("Nodes", em::scaled(8));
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
        ImGui::SameLine(0, 0);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, em::docsPagePadding());
        ImGui::BeginChild("##page", {0, 0}, ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::PopStyleVar();
        g_right = ImGui::GetCursorScreenPos().x + std::min(ImGui::GetContentRegionAvail().x, px() * COLUMN_EMS);
        if (kind_ == PageKind::Scripting)
            drawScriptingPage(catalog);
        else if (kind_ == PageKind::Toolbars)
            drawToolbarsPage();
        else
            drawTypePage(catalog);
        ImGui::Dummy({0, em::docsSectionGap()}); // room after the last entry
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
    section("Scripting", em::docsEntryGap());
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
    section("Editor", em::docsEntryGap());
    if (ImGui::Selectable("Toolbars", kind_ == PageKind::Toolbars))
        kind_ = PageKind::Toolbars;
}

// Every toolbar control's help, bar by bar: the name, its shortcut, the whole text.
void DocsPanel::drawToolbarsPage()
{
    pageTitle("Toolbars");
    const char *bar = "";
    for (const ToolbarHelpEntry &e : toolbarHelpEntries())
    {
        if (std::string_view(bar) != e.bar)
        {
            bar = e.bar;
            section(bar, em::docsSectionGap());
        }
        std::vector<TextRun> head = {{e.name, g_fonts.sansBold, ms::INK}};
        if (*e.shortcut)
            head.push_back({e.shortcut, g_fonts.mono, ms::MUTED, true});
        drawRuns(head, px());
        if (scrollToHelp_ == e.id)
        {
            ImGui::SetScrollHereY(0.0f);
            scrollToHelp_.clear();
        }
        paragraph(e.text, ms::INK);
        ImGui::Dummy({0, em::docsEntryGap()});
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
    pageTitle(p->name);
    if (!p->file.empty())
    {
        ImGui::PushFont(g_fonts.mono, base() * 0.9f);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ms::FAINT), "%s", shortPath(p->file).c_str());
        ImGui::PopFont();
    }
    pageSummary(p->summary, p->details);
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
    pageTitle(t->name);
    if (t->game)
    {
        ImGui::PushFont(g_fonts.mono, base() * 0.9f);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ms::FAINT), "the game's: %s", shortPath(t->file).c_str());
        ImGui::PopFont();
    }

    // Its bases, nearest first, and the types built on it: links.
    std::string go;
    std::vector<std::string> bases, children;
    const std::vector<const CatalogType *> chain = catalog.chain(page_);
    for (auto it = chain.rbegin() + 1; chain.size() > 1 && it != chain.rend(); ++it)
        bases.push_back((*it)->name);
    for (const CatalogType *c : catalog.childrenOf(page_))
        children.push_back(c->name);
    if (!bases.empty())
        go = linkRow("Inherits", bases, " < ");
    if (!children.empty())
        if (std::string clicked = linkRow("Inherited by", children, ", "); !clicked.empty())
            go = clicked;
    if (!go.empty())
        page_ = go;

    pageSummary(t->summary, t->details);
    if (const std::string page = walkthroughFor(catalog, page_); !page.empty())
    {
        ImGui::Dummy({0, em::docsParagraphGap()});
        if (ImGui::Button(("Walkthrough: " + page).c_str()))
            walkthrough_ = page;
    }
    // A page's own members; its bases' are on their pages (the links above).
    members("Properties", t->properties, true);
    members("Signals", t->signals, false);
    members("Methods", t->methods, false);
    // What only code uses: the virtual members a script overrides, then the rest.
    codeEntries("Override", select(t->code, [](const CatalogCode &c) { return c.isVirtual; }), t->code);
    codeEntries("Code", select(t->code, [](const CatalogCode &c) { return !c.isVirtual; }), t->code);
}
