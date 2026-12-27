#include "duality/pc_tools/monitor/monitor_panels.h"

#include "duality/app.h"
#include "duality/audio/audio.h"
#include "duality/core/color.h"
#include "duality/core/input/input.h"
#include "duality/nodes/object/registry.h"
#include "duality/nodes/tree/idle_frames.h"
#include "duality/platform/pc/pc_console.h"
#include "duality/story/loaded_story.h"

#include <algorithm>
#include <cstdio>
#include <initializer_list>
#include <string>

using namespace monitor_style;

namespace {

const char *const SCREEN_NAMES[ENGINE_COUNT] = {"top", "bottom"};

enum Tab : int
{
    TabOverview,
    TabSprites,
    TabGraphics,
    Tab3D,
    TabMemory,
    TabSound,
    TabConsole,
    TabTime,
    TAB_COUNT
};
const char *const TAB_NAMES[TAB_COUNT] = {"Overview", "Sprites", "Graphics memory", "3D", "Memory", "Sound", "Console", "Time"};

// A tab to bring to the front at the next draw (a link in the Overview), or -1.
int tabToOpen = -1;

// The tab that shows a counter in detail.
Tab tabOf(Counter c)
{
    if (c < Counter::SpriteVramTop)
        return TabSprites;
    if (c < Counter::SceneMemory)
        return TabGraphics;
    if (c < Counter::Effects)
        return TabMemory;
    if (c >= Counter::Polygons3D)
        return Tab3D;
    return TabSound;
}

bool perScreen(Counter c) { return c < Counter::SceneMemory; }

// --- Small pieces --------------------------------------------------------------------

void heading(const MonitorPanelInput &in, const char *text)
{
    ImGui::Spacing();
    ImGui::PushFont(in.fonts.sansBold, 0.0f);
    ImGui::TextUnformatted(text);
    ImGui::PopFont();
}

void note(const char *text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, MUTED);
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

// A wrapped tooltip for the last item, after a short hover; `more` (if any) muted below.
void helpTooltip(const char *text, const char *more = nullptr)
{
    if (!text || !*text || !ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        return;
    ImGui::SetNextWindowSize({ImGui::GetFontSize() * 24, 0});
    ImGui::BeginTooltip();
    ImGui::TextWrapped("%s", text);
    if (more)
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(MUTED), "%s", more);
    ImGui::EndTooltip();
}

// A heading with a link to the tab that has the details.
void headingWithLink(const MonitorPanelInput &in, const char *text, Tab tab)
{
    heading(in, text);
    ImGui::SameLine(0, ImGui::GetFontSize());
    ImGui::PushID(text);
    if (ImGui::TextLink("details"))
        tabToOpen = tab;
    ImGui::PopID();
}

// A dot in a screen's colour, then the text on the same line.
void screenDot(int screen)
{
    const float h = ImGui::GetTextLineHeight();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddCircleFilled({p.x + h * 0.3f, p.y + h * 0.5f}, h * 0.22f, screenColour(screen));
    ImGui::Dummy({h * 0.6f, h});
    ImGui::SameLine(0, 4);
}

// A value as text: bytes as KB with one decimal, else the number.
void formatValue(char *out, size_t size, int value, const char *unit)
{
    if (unit[0] == 'B' && value < 1024)
        std::snprintf(out, size, "%d B", value);
    else if (unit[0] == 'B')
        std::snprintf(out, size, "%.1f KB", value / 1024.0);
    else
        std::snprintf(out, size, "%d", value);
}

// A byte count: "96 B" below 1 KB, else "1.5 KB".
void formatBytes(char *out, size_t size, double bytes)
{
    if (bytes < 1024)
        std::snprintf(out, size, "%.0f B", bytes);
    else
        std::snprintf(out, size, "%.1f KB", bytes / 1024.0);
}

// A bar: `value` of `capacity` filled, the highest mark as a tick.
void meter(int value, int highest, int capacity, float width)
{
    const float h = ImGui::GetTextLineHeight() * 0.55f;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float y = p.y + (ImGui::GetTextLineHeight() - h) * 0.5f;
    ImDrawList *draw = ImGui::GetWindowDrawList();
    if (capacity > 0) // no bar without a capacity: the number says it all
    {
        draw->AddRectFilled({p.x, y}, {p.x + width, y + h}, SUNK, 2);
        const float f = std::min(1.0f, float(value) / float(capacity));
        const float m = std::min(1.0f, float(highest) / float(capacity));
        if (f > 0)
            draw->AddRectFilled({p.x, y}, {p.x + width * f, y + h}, fillColour(value, capacity), 2);
        if (highest > 0)
            draw->AddRectFilled({p.x + width * m - 1, y - 2}, {p.x + width * m + 1, y + h + 2},
                                fillColour(highest, capacity));
    }
    ImGui::Dummy({width, ImGui::GetTextLineHeight()});
}

void monoText(const MonitorPanelInput &in, const char *text, ImU32 colour = INK)
{
    ImGui::PushFont(in.fonts.mono, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, colour);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

// A colour for a VRAM run, by kind; textures cycle through a few tints so neighbours differ.
ImU32 runColour(const VramRun &run, int index)
{
    static const ImU32 TINTS[] = {rgb(0x6c8ebf), rgb(0x8f7cc8), rgb(0x5aa390), rgb(0xb98a5e), rgb(0x7c9a4a),
                                  rgb(0xa86f9a)};
    switch (run.kind)
    {
    case VramOwnerKind::Reserved: return FAINT;
    case VramOwnerKind::Unknown: return ERR;
    case VramOwnerKind::Keyboard: return rgb(0xc9a14a);
    case VramOwnerKind::NotMapped: return LINE; // not SUNK: that is free
    case VramOwnerKind::Engine: return rgb(0xc9a14a);
    default: return TINTS[index % int(sizeof TINTS / sizeof TINTS[0])];
    }
}

const char *kindName(VramOwnerKind kind)
{
    switch (kind)
    {
    case VramOwnerKind::Texture: return "texture";
    case VramOwnerKind::Background: return "background";
    case VramOwnerKind::Keyboard: return "keyboard";
    case VramOwnerKind::Label: return "label";
    case VramOwnerKind::Reserved: return "reserved";
    case VramOwnerKind::Unknown: return "unknown";
    case VramOwnerKind::NotMapped: return "not mapped";
    case VramOwnerKind::Engine: return "engine";
    }
    return "?";
}

bool isSelected(const MonitorSelection &selection, const void *node, const void *owner)
{
    return (node && selection.node == node) || (owner && selection.owner == owner);
}

// --- Overview --------------------------------------------------------------------------

void counterRow(const MonitorPanelInput &in, Counter c, int screen)
{
    const CounterInfo &info = counterInfo(c);
    const int now = in.snapshot[c], high = in.marks.highest(c);
    char a[32], b[32], cap[32];
    formatValue(a, sizeof a, now, info.unit);
    formatValue(b, sizeof b, high, info.unit);
    formatValue(cap, sizeof cap, info.capacity, info.unit);

    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    if (screen >= 0)
        screenDot(screen);
    ImGui::TextUnformatted(info.name);
    ImGui::TableNextColumn();
    monoText(in, a);
    ImGui::TableNextColumn();
    monoText(in, b, high > 0 ? fillColour(high, info.capacity, info.failure) : FAINT);
    ImGui::TableNextColumn();
    monoText(in, info.capacity > 0 ? cap : "-", MUTED);
    ImGui::TableNextColumn();
    meter(now, high, info.capacity, ImGui::GetContentRegionAvail().x);
}

// A counter's value in a table cell: its bar (the tick: the highest), then "now / capacity"
// coloured by the highest. The tooltip has the numbers in words.
void counterCell(const MonitorPanelInput &in, Counter c)
{
    const CounterInfo &info = counterInfo(c);
    const int now = in.snapshot[c], high = in.marks.highest(c);
    char a[32], cap[32], text[72];
    formatValue(a, sizeof a, now, info.unit);
    formatValue(cap, sizeof cap, info.capacity, info.unit);
    if (info.capacity > 0)
        std::snprintf(text, sizeof text, "%s / %s", a, cap);
    else
        std::snprintf(text, sizeof text, "%s", a);
    ImGui::BeginGroup();
    if (info.capacity > 0)
    {
        meter(now, high, info.capacity, std::max(24.0f, ImGui::GetContentRegionAvail().x * 0.4f));
        ImGui::SameLine();
    }
    monoText(in, text, high > 0 ? fillColour(high, info.capacity, info.failure) : FAINT);
    ImGui::EndGroup();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
    {
        char b[32];
        formatValue(b, sizeof b, high, info.unit);
        if (info.capacity > 0)
            ImGui::SetTooltip("Now %s; the highest since the scene started: %s (the tick).\nThe DS has room for %s.",
                              a, b, cap);
        else
            ImGui::SetTooltip("Now %s; the highest since the scene started: %s.", a, b);
    }
}

// A row's name, with what it is in its tooltip.
void counterName(Counter c)
{
    ImGui::TextUnformatted(counterInfo(c).name);
    helpTooltip(counterInfo(c).help);
}

// Rows of per-screen counters: the name, then the top and bottom screens side by side.
void screenTable(const MonitorPanelInput &in, const char *id, std::initializer_list<Counter> tops)
{
    if (!ImGui::BeginTable(id, 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
        return;
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 1.5f);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 1.6f);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 1.6f);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        ImGui::TableNextColumn();
        screenDot(s);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(MUTED), "%s", s == 0 ? "Top screen" : "Bottom screen");
    }
    for (Counter top : tops)
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        counterName(top);
        for (int s = 0; s < ENGINE_COUNT; s++)
        {
            ImGui::TableNextColumn();
            ImGui::PushID(s);
            counterCell(in, Counter(int(top) + s));
            ImGui::PopID();
        }
    }
    ImGui::EndTable();
}

// Rows of counters both screens share.
void sharedTable(const MonitorPanelInput &in, const char *id, std::initializer_list<Counter> counters)
{
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
        return;
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 1.5f);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 3.2f);
    for (Counter c : counters)
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        counterName(c);
        ImGui::TableNextColumn();
        counterCell(in, c);
    }
    ImGui::EndTable();
}

// What doesn't fit, or nearly: anything that failed (sprites not drawn), anything full,
// anything past three quarters at its highest. Each links to the tab with the details.
void needsAttention(const MonitorPanelInput &in)
{
    heading(in, "Needs attention");
    int shown = 0;
    for (int i = 0; i < COUNTER_COUNT; i++)
    {
        const Counter c = Counter(i);
        const CounterInfo &info = counterInfo(c);
        const int high = in.marks.highest(c);
        const bool failed = info.failure && high > 0;
        const bool full = !info.failure && info.capacity > 0 && high >= info.capacity;
        const bool close = !info.failure && info.capacity > 0 && high * 4 >= info.capacity * 3;
        if (!failed && !full && !close)
            continue;
        char where[32] = "";
        if (perScreen(c))
            std::snprintf(where, sizeof where, " on the %s screen", SCREEN_NAMES[i % 2]);
        char cap[32], b[32], line[160], more[64];
        formatValue(b, sizeof b, high, info.unit);
        formatValue(cap, sizeof cap, info.capacity, info.unit);
        if (failed)
            std::snprintf(line, sizeof line, "%s%s: up to %s at once this scene", info.name, where, b);
        else
            std::snprintf(line, sizeof line, "%s%s: %s, at most %s of %s", info.name, where,
                          full ? "full" : "nearly full", b, cap);
        ImGui::PushID(i);
        ImGui::PushStyleColor(ImGuiCol_Text, failed || full ? ERR : WARN);
        if (ImGui::Selectable(line))
            tabToOpen = tabOf(c);
        ImGui::PopStyleColor();
        ImGui::PopID();
        std::snprintf(more, sizeof more, "Click for the %s tab.", TAB_NAMES[tabOf(c)]);
        helpTooltip(info.help, more);
        shown++;
    }
    if (shown == 0)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, OK);
        ImGui::TextUnformatted("Nothing: everything fits, with room to spare.");
        ImGui::PopStyleColor();
    }
}

void overview(const MonitorPanelInput &in)
{
    note("What the scene uses of the DS's fixed resources. A bar's tick is the highest since the scene started: "
         "that is what has to fit. Hover a name to see what it is.");
    needsAttention(in);

    headingWithLink(in, "Sprites", TabSprites);
    screenTable(in, "sprites", {Counter::SpritesTop, Counter::MatricesTop});

    headingWithLink(in, "Graphics memory", TabGraphics);
    screenTable(in, "graphics",
                {Counter::SpriteVramTop, Counter::ImageTilesTop, Counter::LabelTilesTop, Counter::Palettes4Top,
                 Counter::Palettes8Top, Counter::BgPalettesTop, Counter::LabelPalettesTop});

    headingWithLink(in, "Memory", TabMemory);
    sharedTable(in, "memory", {Counter::SceneMemory, Counter::FrameMemory, Counter::Nodes, Counter::Connections,
                               Counter::Tweens, Counter::TweenSteps, Counter::Coroutines,
                          Counter::CoroutineFrameLargest, Counter::GroupMemberships,
                               Counter::MapChunks, Counter::MapChunkStalls});

    headingWithLink(in, "Sound", TabSound);
    sharedTable(in, "sound", {Counter::Effects, Counter::StreamGaps});

    if (story::loadedCount() > 0)
    {
        heading(in, "Stories");
        sharedTable(in, "stories",
                    {Counter::InkStringBytes, Counter::InkStrings, Counter::InkGlobalVariables, Counter::InkRuntimeStack,
                     Counter::InkReferenceStack, Counter::InkEvalStack, Counter::InkContainerDepth,
                     Counter::InkThreadDepth, Counter::InkChoices, Counter::InkActiveTags, Counter::InkOutputSize,
                     Counter::InkLists, Counter::InkListFlags, Counter::InkEditableLists,
                     Counter::InkVariableObservers});
    }

    // Only once the scene uses 3D (draws, or holds 3D textures).
    if (in.marks.highest(Counter::Vertices3D) > 0 || in.marks.highest(Counter::TextureMemory3D) > 0)
    {
        headingWithLink(in, "3D", Tab3D);
        sharedTable(in, "3d", {Counter::Polygons3D, Counter::Vertices3D, Counter::GeometryWords, Counter::GeometryCalls,
                               Counter::ParticleRoom, Counter::TextureMemory3D, Counter::TexturePalettes3D});
    }
}

// --- 3D ----------------------------------------------------------------------------------

void quadRows(const MonitorPanelInput &in)
{
    if (!in.snapshot.quads.empty() && ImGui::TreeNode("quads", "Sprites as quads (%d)", int(in.snapshot.quads.size())))
    {
        note("Front to back: each sprite the 3D engine draws as a quad, and why (docs/learning/3d.html, 5g).");
        const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                                      ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY;
        if (ImGui::BeginTable("quadrows", 3, flags, ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 12)))
        {
            ImGui::TableSetupColumn("Node");
            ImGui::TableSetupColumn("Texture");
            ImGui::TableSetupColumn("Why a quad");
            ImGui::TableHeadersRow();
            ImGuiListClipper clipper;
            clipper.Begin(int(in.snapshot.quads.size()));
            while (clipper.Step())
                for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++)
                {
                    const QuadRow &row = in.snapshot.quads[size_t(i)];
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(row.name);
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(row.texture);
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(row.reason);
                }
            ImGui::EndTable();
        }
        ImGui::TreePop();
    }
}

// --- Sprites -----------------------------------------------------------------------------

void spritesFor(const MonitorPanelInput &in, int s, MonitorSelection &selection)
{
    const Counter sprites = Counter(int(Counter::SpritesTop) + s), matrices = Counter(int(Counter::MatricesTop) + s);
    char line[160];
    std::snprintf(line, sizeof line, "%d of %d sprites (highest %d)  ·  %d of %d rotation/scale slots (highest %d)",
                  in.snapshot[sprites], MAX_SPRITES, in.marks.highest(sprites), in.snapshot[matrices], MAX_MATRICES,
                  in.marks.highest(matrices));
    ImGui::TextUnformatted(line);
    const int dropped = in.snapshot[Counter(int(Counter::DroppedTop) + s)];
    const int unrotated = in.snapshot[Counter(int(Counter::UnrotatedTop) + s)];
    if (dropped || unrotated)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ERR);
        ImGui::Text("%d sprites not drawn (over %d), %d drawn unrotated (all %d slots taken)", dropped, MAX_SPRITES,
                    unrotated, MAX_MATRICES);
        ImGui::PopStyleColor();
    }
    note("Every hardware sprite on this screen, front to back (the hardware's list, OAM: entry 0 is drawn in "
         "front). Click a row to outline its sprite in the game window.");

    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV |
                                  ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_Resizable;
    if (!ImGui::BeginTable("oam", 7, flags, ImGui::GetContentRegionAvail()))
        return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthStretch, 0.4f);
    ImGui::TableSetupColumn("node", ImGuiTableColumnFlags_WidthStretch, 2.0f);
    ImGui::TableSetupColumn("type", ImGuiTableColumnFlags_WidthStretch, 1.4f);
    ImGui::TableSetupColumn("texture", ImGuiTableColumnFlags_WidthStretch, 2.0f);
    ImGui::TableSetupColumn("x, y", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("size", ImGuiTableColumnFlags_WidthStretch, 0.9f);
    ImGui::TableSetupColumn("rot/scale slot", ImGuiTableColumnFlags_WidthStretch, 0.9f);
    ImGui::TableHeadersRow();
    const std::vector<SpriteRow> &rows = in.snapshot.sprites[s];
    for (int i = 0; i < int(rows.size()); i++)
    {
        const SpriteRow &r = rows[size_t(i)];
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        char id[16];
        std::snprintf(id, sizeof id, "%d", i);
        ImGui::PushID(i);
        ImGui::PushFont(in.fonts.mono, 0.0f);
        if (ImGui::Selectable(id, isSelected(selection, r.node, nullptr), ImGuiSelectableFlags_SpanAllColumns))
            selection = selection.node == r.node ? MonitorSelection{} : MonitorSelection{r.node, nullptr};
        ImGui::PopFont();
        ImGui::PopID();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(r.name);
        ImGui::TableNextColumn();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(BOTTOM), "%s", r.type);
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(r.texture);
        char text[32];
        ImGui::TableNextColumn();
        std::snprintf(text, sizeof text, "%d, %d", r.oam.x, r.oam.y);
        monoText(in, text);
        ImGui::TableNextColumn();
        std::snprintf(text, sizeof text, "%dx%d%s", r.oam.width, r.oam.height, r.oam.format == SpriteFormat::Bpp4 ? " 4" : " 8");
        monoText(in, text);
        ImGui::TableNextColumn();
        if (r.oam.matrix >= 0)
        {
            std::snprintf(text, sizeof text, "%d%s", r.oam.matrix, r.oam.doubleSize ? " 2x" : "");
            monoText(in, text);
        }
        else
            monoText(in, "-", FAINT);
    }
    ImGui::EndTable();
}

template <class Body>
void screenTabs(const char *id, Body body)
{
    if (!ImGui::BeginTabBar(id))
        return;
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        ImGui::PushStyleColor(ImGuiCol_TabSelectedOverline, screenColour(s));
        const bool open = ImGui::BeginTabItem(s == 0 ? "Top screen" : "Bottom screen");
        ImGui::PopStyleColor();
        if (open)
        {
            body(s);
            ImGui::EndTabItem();
        }
    }
    ImGui::EndTabBar();
}

// --- VRAM ----------------------------------------------------------------------------------

int runBytes(const VramMap &map, const VramRun &run) { return run.bytes > 0 ? run.bytes : run.count * map.blockBytes; }

void vramMap(const MonitorPanelInput &in, const VramMap &map, MonitorSelection &selection)
{
    heading(in, map.title);
    const int blocks = map.blocks - map.notMapped; // the ones that can be used
    const int totalBytes = blocks * map.blockBytes;
    int usedBytes = 0; // exact: runs in 3D memory may share blocks
    for (const VramRun &run : map.runs)
        if (run.kind != VramOwnerKind::NotMapped)
            usedBytes += runBytes(map, run);
    char line[200];
    std::snprintf(line, sizeof line, "%.1f of %.0f KB used (%d of %d blocks of %d B)  ·  largest free run %.1f KB",
                  usedBytes / 1024.0, totalBytes / 1024.0, map.used, blocks, map.blockBytes,
                  map.largestFree * map.blockBytes / 1024.0);
    ImGui::TextUnformatted(line);
    const int freeBlocks = blocks - map.used;
    if (freeBlocks > 0 && map.largestFree < freeBlocks)
    {
        std::snprintf(line, sizeof line, "fragmented: %d free blocks, but at most %d in a row", freeBlocks,
                      map.largestFree);
        ImGui::PushStyleColor(ImGuiCol_Text, WARN);
        ImGui::TextUnformatted(line);
        ImGui::PopStyleColor();
    }

    // The map: one cell per block, 64 per row.
    constexpr int PER_ROW = 64;
    const float avail = ImGui::GetContentRegionAvail().x;
    const float cell = std::max(3.0f, std::min(9.0f, avail / PER_ROW));
    const int rows = (map.blocks + PER_ROW - 1) / PER_ROW;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImDrawList *draw = ImGui::GetWindowDrawList();
    ImGui::InvisibleButton(map.title, {cell * PER_ROW, cell * float(rows)});
    const bool hovered = ImGui::IsItemHovered();
    const bool clicked = ImGui::IsItemClicked();
    int hoveredRun = -1;
    if (hovered)
    {
        const ImVec2 m = ImGui::GetMousePos();
        const int col = int((m.x - origin.x) / cell), row = int((m.y - origin.y) / cell);
        const int block = row * PER_ROW + col;
        if (col >= 0 && col < PER_ROW && block >= 0 && block < map.blocks)
            hoveredRun = map.runAt[block];
    }
    for (int b = 0; b < map.blocks; b++)
    {
        const float x = origin.x + float(b % PER_ROW) * cell, y = origin.y + float(b / PER_ROW) * cell;
        const int r = map.runAt[b];
        ImU32 c = SUNK;
        if (r >= 0)
        {
            const VramRun &run = map.runs[size_t(r)];
            c = isSelected(selection, nullptr, run.owner) ? TOP : r == hoveredRun ? BOTTOM : runColour(run, r);
        }
        draw->AddRectFilled({x, y}, {x + cell - 1, y + cell - 1}, c);
    }
    if (hoveredRun >= 0)
    {
        const VramRun &run = map.runs[size_t(hoveredRun)];
        ImGui::SetTooltip("%s (%s)\nblocks %d-%d: %.2f KB\n%d user%s", run.name, kindName(run.kind), run.first,
                          run.first + run.count - 1, runBytes(map, run) / 1024.0, run.users,
                          run.users == 1 ? "" : "s");
        if (clicked && run.owner)
            selection = selection.owner == run.owner ? MonitorSelection{} : MonitorSelection{nullptr, run.owner};
    }

    // The owners, largest first.
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp;
    if (!ImGui::BeginTable(map.title, 4, flags))
        return;
    ImGui::TableSetupColumn("owner", ImGuiTableColumnFlags_WidthStretch, 2.5f);
    ImGui::TableSetupColumn("kind", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("size", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("users", ImGuiTableColumnFlags_WidthStretch, 0.6f);
    ImGui::TableHeadersRow();
    for (int r = 0; r < int(map.runs.size()); r++)
    {
        const VramRun &run = map.runs[size_t(r)];
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        const float h = ImGui::GetTextLineHeight();
        const ImVec2 p = ImGui::GetCursorScreenPos();
        draw->AddRectFilled({p.x, p.y + h * 0.25f}, {p.x + h * 0.5f, p.y + h * 0.75f}, runColour(run, r), 1);
        ImGui::Dummy({h * 0.5f, h});
        ImGui::SameLine(0, 6);
        ImGui::PushID(r);
        if (ImGui::Selectable(run.name, isSelected(selection, nullptr, run.owner), ImGuiSelectableFlags_SpanAllColumns) &&
            run.owner)
            selection = selection.owner == run.owner ? MonitorSelection{} : MonitorSelection{nullptr, run.owner};
        ImGui::PopID();
        ImGui::TableNextColumn();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(MUTED), "%s", kindName(run.kind));
        ImGui::TableNextColumn();
        char size[32];
        formatBytes(size, sizeof size, double(runBytes(map, run)));
        monoText(in, size);
        ImGui::TableNextColumn();
        std::snprintf(size, sizeof size, "%d", run.users);
        monoText(in, size);
    }
    ImGui::EndTable();
}

// --- Palettes ------------------------------------------------------------------------------

void paletteBank(const MonitorPanelInput &in, const PaletteBank &bank)
{
    int used = 0, takeable = 0;
    for (const PaletteSlotRow &slot : bank.slots)
    {
        used += slot.users > 0 && !slot.shared;
        takeable += !slot.shared;
    }
    char title[96];
    std::snprintf(title, sizeof title, "%s: %d of %d slots", bank.title, used, takeable);
    heading(in, title);
    if (!ImGui::BeginTable(bank.title, 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
        return;
    ImGui::TableSetupColumn("slot", ImGuiTableColumnFlags_WidthStretch, 0.4f);
    ImGui::TableSetupColumn("colours", ImGuiTableColumnFlags_WidthStretch, 2.4f);
    ImGui::TableSetupColumn("users", ImGuiTableColumnFlags_WidthStretch, 0.5f);
    ImGui::TableSetupColumn("used by", ImGuiTableColumnFlags_WidthStretch, 2.4f);
    ImGui::TableHeadersRow();
    for (int i = 0; i < int(bank.slots.size()); i++)
    {
        const PaletteSlotRow &slot = bank.slots[size_t(i)];
        if (slot.users == 0 && !slot.shared && slot.owners.empty())
            continue; // free slots: only counted
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        char text[16];
        std::snprintf(text, sizeof text, "%d", i);
        monoText(in, text);
        ImGui::TableNextColumn();
        if (slot.colours > 0)
        {
            // Swatches, in up to two rows of 32.
            const float sw = std::max(4.0f, std::min(10.0f, ImGui::GetContentRegionAvail().x / 32.0f));
            const int shown = std::min(slot.colours, 64);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImDrawList *draw = ImGui::GetWindowDrawList();
            for (int c = 0; c < shown; c++)
            {
                const uint16_t rgb15 = slot.colors[c + 1];
                const ImU32 col = IM_COL32((rgb15 & 31) * 255 / 31, ((rgb15 >> 5) & 31) * 255 / 31,
                                           ((rgb15 >> 10) & 31) * 255 / 31, 255);
                const float x = p.x + float(c % 32) * sw, y = p.y + float(c / 32) * sw;
                draw->AddRectFilled({x, y}, {x + sw - 1, y + sw - 1}, col);
            }
            ImGui::Dummy({sw * 32, sw * float((shown + 31) / 32)});
            if (slot.colours > shown)
            {
                ImGui::SameLine();
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(MUTED), "+%d", slot.colours - shown);
            }
        }
        else
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(MUTED), "%s", slot.shared ? "the shared palette" : "-");
        ImGui::TableNextColumn();
        std::snprintf(text, sizeof text, "%d", slot.shared ? int(slot.owners.size()) : slot.users);
        monoText(in, text);
        ImGui::TableNextColumn();
        std::string owners;
        for (size_t o = 0; o < slot.owners.size(); o++)
            owners += (o ? ", " : "") + std::string(slot.owners[o]);
        ImGui::TextWrapped("%s", owners.empty() ? "-" : owners.c_str());
    }
    ImGui::EndTable();
}

// Video memory and palettes: does the art fit?
void graphics(const MonitorPanelInput &in, MonitorSelection &selection)
{
    screenTabs("graphics screens", [&](int s) {
        ImGui::BeginChild("graphics", {0, 0});
        note("Where this screen's art lives. Video memory is cut into blocks: each map below is one area, a cell per "
             "block. Hover a block to see whose it is; click it to outline the sprites using that texture.");
        vramMap(in, in.snapshot.spriteVram[s], selection);
        vramMap(in, in.snapshot.imageTiles[s], selection);
        vramMap(in, in.snapshot.labelTiles[s], selection);
        ImGui::Spacing();
        ImGui::Separator();
        note("Palettes: textures with exactly the same colours share a slot. The first 256-colour slot is the "
             "shared palette of generated (procedural) textures.");
        for (const PaletteBank &bank : in.snapshot.palettes[s])
            paletteBank(in, bank);
        ImGui::EndChild();
    });
}

// --- Memory --------------------------------------------------------------------------------

void meshDraws(const MonitorPanelInput &in)
{
    const std::vector<MeshDrawRow> &rows = in.snapshot.meshDraws;
    int polygons = 0;
    for (const MeshDrawRow &r : rows)
        polygons += r.polygons;
    char title[96];
    std::snprintf(title, sizeof title, "Meshes drawn this frame: %d nodes, %d polygons sent", int(rows.size()), polygons);
    heading(in, title);
    note("Most polygons first. Polygons and vertices as sent: the hardware then drops back faces and what is "
         "off screen, so it keeps fewer (the 3D polygons counter). Culled meshes aren't listed.");
    if (rows.empty())
        return;
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY;
    const float height = ImGui::GetTextLineHeightWithSpacing() * float(std::min<size_t>(rows.size(), 12) + 1.5f);
    if (!ImGui::BeginTable("meshdraws", 6, flags, ImVec2(0, height)))
        return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("node", ImGuiTableColumnFlags_WidthStretch, 2.0f);
    ImGui::TableSetupColumn("mesh", ImGuiTableColumnFlags_WidthStretch, 2.0f);
    ImGui::TableSetupColumn("surfaces", ImGuiTableColumnFlags_WidthStretch, 0.7f);
    ImGui::TableSetupColumn("polygons", ImGuiTableColumnFlags_WidthStretch, 0.8f);
    ImGui::TableSetupColumn("vertices", ImGuiTableColumnFlags_WidthStretch, 0.8f);
    ImGui::TableSetupColumn("sent", ImGuiTableColumnFlags_WidthStretch, 0.8f);
    ImGui::TableHeadersRow();
    ImGuiListClipper clipper;
    clipper.Begin(int(rows.size()));
    char text[32];
    while (clipper.Step())
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++)
        {
            const MeshDrawRow &r = rows[size_t(i)];
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(r.name);
            ImGui::TableNextColumn();
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(MUTED), "%s", r.mesh);
            ImGui::TableNextColumn();
            std::snprintf(text, sizeof text, "%d", r.surfaces);
            monoText(in, text);
            ImGui::TableNextColumn();
            std::snprintf(text, sizeof text, "%d", r.polygons);
            monoText(in, text);
            ImGui::TableNextColumn();
            std::snprintf(text, sizeof text, "%d", r.vertices);
            monoText(in, text);
            ImGui::TableNextColumn();
            formatBytes(text, sizeof text, double(r.bytes));
            monoText(in, text);
        }
    ImGui::EndTable();
}

void particleEmitters(const MonitorPanelInput &in)
{
    const std::vector<ParticleRow> &rows = in.snapshot.particleEmitters;
    if (rows.empty())
        return;
    heading(in, "Particle emitters");
    note("Each Particles3D node, most particles first. Each particle drawn is one polygon.");
    if (!ImGui::BeginTable("emitters", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
        return;
    ImGui::TableSetupColumn("node", ImGuiTableColumnFlags_WidthStretch, 3.0f);
    ImGui::TableSetupColumn("layers", ImGuiTableColumnFlags_WidthStretch, 0.8f);
    ImGui::TableSetupColumn("alive", ImGuiTableColumnFlags_WidthStretch, 0.8f);
    ImGui::TableHeadersRow();
    char text[32];
    for (const ParticleRow &r : rows)
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(r.name);
        ImGui::TableNextColumn();
        std::snprintf(text, sizeof text, "%d", r.layers);
        monoText(in, text);
        ImGui::TableNextColumn();
        std::snprintf(text, sizeof text, "%d", r.alive);
        monoText(in, text);
    }
    ImGui::EndTable();
}

void threeD(const MonitorPanelInput &in, MonitorSelection &selection)
{
    ImGui::BeginChild("3d", {0, 0});
    note("What the scene's 3D uses: the hardware's polygon and vertex room, the command list, particles, and the "
         "video memory the VRAM recipe gives to 3D textures (docs/learning/3d.html).");

    heading(in, "Polygons and commands");
    sharedTable(in, "3d frame", {Counter::Polygons3D, Counter::Vertices3D, Counter::BusiestLine3D, Counter::GeometryWords,
                                 Counter::GeometryWordsSent, Counter::GeometryCalls, Counter::MeshesCulled3D,
                                 Counter::OutlinesLeftOut3D});
    meshDraws(in);

    heading(in, "Particles and Sprite3Ds");
    sharedTable(in, "3d particles", {Counter::ParticleRoom, Counter::ParticlesDrawn, Counter::Sprites3DDrawn});
    particleEmitters(in);

    heading(in, "2D sprites drawn through 3D");
    sharedTable(in, "3d quads", {Counter::QuadSprites, Counter::QuadsOutOfOrder, Counter::QuadsOverBudget,
                                 Counter::OverbrightLeftOut});
    quadRows(in);

    ImGui::Spacing();
    ImGui::Separator();
    const VramMap &texels = in.snapshot.textureMemory3D;
    if (texels.blocks - texels.notMapped == 0)
        note("The VRAM recipe gives 3D no texture memory: 3D is drawn untextured, and sprites go through OAM. "
             "The \"3D\" recipes map texture slots.");
    else
    {
        note("Texture memory: each cell is 512 bytes, so a small texture shares a cell with its neighbours (the "
             "sizes in the table are exact). Slots the recipe doesn't map are dark grey.");
        sharedTable(in, "3d textures", {Counter::TextureMemory3D, Counter::TexturePalettes3D});
        vramMap(in, texels, selection);
        vramMap(in, in.snapshot.texturePalettes3D, selection);
    }
    ImGui::EndChild();
}

void memory(const MonitorPanelInput &in)
{
    ImGui::BeginChild("memory", {0, 0});
    note("Main memory the scene takes, and the engine's fixed pools: past a pool's size the engine stops with a "
         "message saying which define to raise.");
    heading(in, "Scene memory");
    if (ImGui::BeginTable("memory counters", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("resource", ImGuiTableColumnFlags_WidthStretch, 2.2f);
        ImGui::TableSetupColumn("now", ImGuiTableColumnFlags_WidthStretch, 0.8f);
        ImGui::TableSetupColumn("highest", ImGuiTableColumnFlags_WidthStretch, 0.8f);
        ImGui::TableSetupColumn("of", ImGuiTableColumnFlags_WidthStretch, 0.8f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 1.6f);
        ImGui::TableHeadersRow();
        for (Counter c : {Counter::SceneMemory, Counter::FrameMemory, Counter::Nodes, Counter::Connections,
                          Counter::Tweens, Counter::TweenSteps, Counter::Coroutines,
                          Counter::CoroutineFrameLargest, Counter::GroupMemberships})
            counterRow(in, c, -1);
        ImGui::EndTable();
    }
    note("Sizes are the PC's: pointers take 8 bytes here and 4 on the DS, so nodes are larger here than on the DS. "
         "Counts are exact.");

    heading(in, "Scene pools");
    if (in.snapshot.pools.empty())
        note("No ScenePool in this scene.");
    else if (ImGui::BeginTable("pools", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("scene", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("live / slots", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn("reserved", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableHeadersRow();
        for (const PoolRow &p : in.snapshot.pools)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(p.scene);
            ImGui::TableNextColumn();
            char text[48];
            std::snprintf(text, sizeof text, "%d / %d%s", p.active, p.capacity, p.grows ? ", grows" : "");
            if (p.grows)
                monoText(in, text);
            else
                monoText(in, text, fillColour(p.active, p.capacity));
            ImGui::TableNextColumn();
            formatBytes(text, sizeof text, double(p.bytes));
            monoText(in, text);
        }
        ImGui::EndTable();
    }

    heading(in, "Nodes by type");
    if (ImGui::BeginTable("types", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("type", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("count", ImGuiTableColumnFlags_WidthStretch, 0.7f);
        ImGui::TableSetupColumn("each", ImGuiTableColumnFlags_WidthStretch, 0.7f);
        ImGui::TableSetupColumn("bytes", ImGuiTableColumnFlags_WidthStretch, 0.9f);
        ImGui::TableHeadersRow();
        for (const NodeTypeRow &r : in.snapshot.nodeTypes)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(BOTTOM), "%s", r.type->name);
            char text[32];
            ImGui::TableNextColumn();
            std::snprintf(text, sizeof text, "%d", r.count);
            monoText(in, text);
            ImGui::TableNextColumn();
            std::snprintf(text, sizeof text, "%u B", unsigned(r.type->size));
            monoText(in, text, MUTED);
            ImGui::TableNextColumn();
            formatBytes(text, sizeof text, double(r.bytes));
            monoText(in, text);
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
}

// --- Audio ---------------------------------------------------------------------------------

void sound(const MonitorPanelInput &in)
{
    note("What is playing now.");
    heading(in, "Music");
    monoText(in, in.snapshot.music ? in.snapshot.music->name : "(none)", in.snapshot.music ? INK : FAINT);
    heading(in, "Jingle");
    monoText(in, in.snapshot.jingle ? in.snapshot.jingle->name : "(none)", in.snapshot.jingle ? INK : FAINT);

    char title[64];
    std::snprintf(title, sizeof title, "Effects: %d playing (highest %d)", in.snapshot[Counter::Effects],
                  in.marks.highest(Counter::Effects));
    heading(in, title);
    note("By the engine's clock: each effect counts until its length has passed. The DS has 16 channels, shared "
         "with the music's.");
    if (!in.snapshot.effects.empty() &&
        ImGui::BeginTable("effects", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("effect", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("time left", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableHeadersRow();
        for (const PlayingEffect &e : in.snapshot.effects)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(e.sound->name);
            ImGui::TableNextColumn();
            char text[32];
            std::snprintf(text, sizeof text, "%.2f s", e.framesLeft / 60.0);
            monoText(in, text);
        }
        ImGui::EndTable();
    }
}

// --- Console -------------------------------------------------------------------------------

void console(const MonitorPanelInput &in)
{
    note("The console's own hardware as the PC host stands it in: the microphone, the battery, the backlight.");
    PcConsole &c = pcConsole();

    heading(in, "Microphone");
    if (!c.micActive)
        note("Off: the game doesn't use it (no action has Mic; no micLevel() or recording).");
    else
    {
        note(c.micOpen ? "The computer's default recording device. M over the game's window, or Blow here, is a blow."
                       : "No recording device: the level stays 0. M over the game's window, or Blow here, is a blow.");
        char text[64];
        std::snprintf(text, sizeof text, "level %.2f, threshold %.2f%s", c.micLevel / 4096.0,
                      input::micThreshold().raw() / 4096.0, c.micLevel >= input::micThreshold().raw() ? ": Mic held" : "");
        monoText(in, text);
        meter(c.micLevel, input::micThreshold().raw(), 4096, ImGui::GetFontSize() * 14);
        ImGui::Button("Blow (hold)");
        c.blowFromMonitor = ImGui::IsItemActive();
    }
    if (const Recording *r = audio::recording())
    {
        char text[64];
        std::snprintf(text, sizeof text, "recording: %.2f of %.2f s", r->length() / double(platform::MIC_RATE),
                      r->capacity() / double(platform::MIC_RATE));
        monoText(in, text);
    }

    heading(in, "Battery");
    bool chosen = c.batteryOverride >= 0;
    if (ImGui::Checkbox("Choose the level (else the computer's)", &chosen))
        c.batteryOverride = chosen ? 15 : -1;
    if (chosen)
    {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
        ImGui::SliderInt("level (0-15; 3 or less is low)", &c.batteryOverride, 0, 15);
        ImGui::Checkbox("charging", &c.chargingOverride);
    }
    note("os::battery() asks at most once a second: a change shows within a second. A DS knows only high (15) or "
         "low (3); a DSi measures 0-15.");

    heading(in, "Backlight");
    char light[48];
    std::snprintf(light, sizeof light, "level %d of 5%s", c.backlight, c.backlight == 0 ? " (off)" : "");
    monoText(in, light);
    note("As os::setBacklight left it; the window dims to match.");
}

// --- Time ----------------------------------------------------------------------------------

void timing(const MonitorPanelInput &in)
{
    note("How long each stage of a frame takes on this PC, in microseconds, over the last 4 seconds. Use it to see "
         "which stage grows. It doesn't say whether the DS keeps 60 frames a second: the DS is much slower, and "
         "differently so. On the DS (melonDS), dropped frames are logged once a second with the stages that took "
         "the time, and app::showFrameTimes(true) shows the DS's own timings on the bottom screen.");
    ImGui::Text("Idle frames in the last second: %d of 60", app::idleFramesLastSecond());
    ImGui::SameLine();
    ImGui::TextDisabled(idle_frames::enabled() ? "(on: a frame where nothing changed is skipped, and its stages show 0)"
                                               : "(off: project.json's lowProcessorMode turns it on)");
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp;
    if (!ImGui::BeginTable("stages", 5, flags))
        return;
    ImGui::TableSetupColumn("stage", ImGuiTableColumnFlags_WidthStretch, 1.4f);
    ImGui::TableSetupColumn("last", ImGuiTableColumnFlags_WidthStretch, 0.6f);
    ImGui::TableSetupColumn("average", ImGuiTableColumnFlags_WidthStretch, 0.6f);
    ImGui::TableSetupColumn("highest", ImGuiTableColumnFlags_WidthStretch, 0.6f);
    ImGui::TableSetupColumn("last 4 s", ImGuiTableColumnFlags_WidthStretch, 2.0f);
    ImGui::TableHeadersRow();
    static float series[FrameHistory::FRAMES];
    for (int stage = 0; stage < TIMED_STAGE_COUNT; stage++)
    {
        const bool host = stage >= FRAME_STAGE_COUNT;
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(host ? MUTED : INK), "%s",
                           host ? HOST_STAGE_NAMES[stage - FRAME_STAGE_COUNT] : FRAME_STAGE_NAMES[stage]);
        char text[32];
        ImGui::TableNextColumn();
        std::snprintf(text, sizeof text, "%.0f", double(in.history.latest(stage)));
        monoText(in, text);
        ImGui::TableNextColumn();
        std::snprintf(text, sizeof text, "%.0f", double(in.history.average(stage)));
        monoText(in, text);
        ImGui::TableNextColumn();
        std::snprintf(text, sizeof text, "%.0f", double(in.history.highest(stage)));
        monoText(in, text, MUTED);
        ImGui::TableNextColumn();
        in.history.series(stage, series);
        ImGui::PushID(stage);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, SUNK);
        ImGui::PlotLines("", series, FrameHistory::FRAMES, 0, nullptr, 0.0f, std::max(1.0f, in.history.highest(stage)),
                         {ImGui::GetContentRegionAvail().x, ImGui::GetTextLineHeight() * 1.2f});
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
    ImGui::EndTable();
}

} // namespace

namespace monitor_panels {

bool draw(const MonitorPanelInput &in, MonitorSelection &selection)
{
    const ImGuiViewport *viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::Begin("resources", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);

    // The header: what runs, and the marks' reset.
    ImGui::PushFont(in.fonts.sansBold, 0.0f);
    ImGui::TextUnformatted(in.sceneName);
    ImGui::PopFont();
    ImGui::SameLine();
    char text[64];
    std::snprintf(text, sizeof text, "frame %u", unsigned(in.frame));
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(MUTED), "%s", text);
    const float buttonWidth = ImGui::CalcTextSize("Reset highest").x + ImGui::GetStyle().FramePadding.x * 2;
    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - buttonWidth);
    const bool reset = ImGui::Button("Reset highest");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Forget the highest values (they also reset when the scene changes)");

    if (ImGui::BeginTabBar("panels"))
    {
        const int opening = tabToOpen; // a link sets it while the Overview draws: used at the next draw
        tabToOpen = -1;
        for (int t = 0; t < TAB_COUNT; t++)
        {
            const ImGuiTabItemFlags flags = opening == t ? ImGuiTabItemFlags_SetSelected : 0;
            if (!ImGui::BeginTabItem(TAB_NAMES[t], nullptr, flags))
                continue;
            switch (Tab(t))
            {
            case TabOverview:
                ImGui::BeginChild("overview", {0, 0});
                overview(in);
                ImGui::EndChild();
                break;
            case TabSprites: screenTabs("sprite screens", [&](int s) { spritesFor(in, s, selection); }); break;
            case TabGraphics: graphics(in, selection); break;
            case Tab3D: threeD(in, selection); break;
            case TabMemory: memory(in); break;
            case TabSound: sound(in); break;
            case TabConsole: console(in); break;
            case TabTime: timing(in); break;
            case TAB_COUNT: break;
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
    return reset;
}

} // namespace monitor_panels
