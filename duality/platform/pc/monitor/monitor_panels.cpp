#include "duality/platform/pc/monitor/monitor_panels.h"

#include "duality/audio/audio.h"
#include "duality/core/color.h"
#include "duality/nodes/object/registry.h"

#include <algorithm>
#include <cstdio>
#include <string>

using namespace monitor_style;

namespace {

const char *const SCREEN_NAMES[SCREEN_COUNT] = {"top", "bottom"};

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

void overview(const MonitorPanelInput &in)
{
    struct Group
    {
        const char *title;
        Counter first;
        int count;
        bool perScreen;
    };
    const Group groups[] = {
        {"Sprites", Counter::SpritesTop, 8, true},
        {"VRAM", Counter::SpriteVramTop, 6, true},
        {"Palettes", Counter::Palettes4Top, 8, true},
        {"Memory and pools", Counter::SceneMemory, 6, false},
        {"Sound", Counter::Effects, 1, false},
    };
    note("Now, and the highest since the scene started (the tick on each bar). The highest is what has to fit on "
         "the DS.");
    for (const Group &g : groups)
    {
        heading(in, g.title);
        if (!ImGui::BeginTable(g.title, 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
            continue;
        ImGui::TableSetupColumn("resource", ImGuiTableColumnFlags_WidthStretch, 2.2f);
        ImGui::TableSetupColumn("now", ImGuiTableColumnFlags_WidthStretch, 0.8f);
        ImGui::TableSetupColumn("highest", ImGuiTableColumnFlags_WidthStretch, 0.8f);
        ImGui::TableSetupColumn("of", ImGuiTableColumnFlags_WidthStretch, 0.8f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 1.6f);
        ImGui::TableHeadersRow();
        for (int i = 0; i < g.count; i++)
            counterRow(in, Counter(int(g.first) + i), g.perScreen ? i % 2 : -1);
        ImGui::EndTable();
    }
}

// --- Sprites -----------------------------------------------------------------------------

void spritesFor(const MonitorPanelInput &in, int s, MonitorSelection &selection)
{
    const Counter sprites = Counter(int(Counter::SpritesTop) + s), matrices = Counter(int(Counter::MatricesTop) + s);
    char line[160];
    std::snprintf(line, sizeof line, "%d of %d entries (highest %d)  ·  %d of %d matrices (highest %d)",
                  in.snapshot[sprites], MAX_SPRITES, in.marks.highest(sprites), in.snapshot[matrices], MAX_MATRICES,
                  in.marks.highest(matrices));
    ImGui::TextUnformatted(line);
    const int dropped = in.snapshot[Counter(int(Counter::DroppedTop) + s)];
    const int unrotated = in.snapshot[Counter(int(Counter::UnrotatedTop) + s)];
    if (dropped || unrotated)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ERR);
        ImGui::Text("%d sprites not drawn (OAM full), %d drawn unrotated (matrices full)", dropped, unrotated);
        ImGui::PopStyleColor();
    }
    note("OAM order is draw order: entry 0 is in front. Click a row to outline the sprite in the game.");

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
    ImGui::TableSetupColumn("matrix", ImGuiTableColumnFlags_WidthStretch, 0.7f);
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
    for (int s = 0; s < SCREEN_COUNT; s++)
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

void vramMap(const MonitorPanelInput &in, const VramMap &map, MonitorSelection &selection)
{
    heading(in, map.title);
    const int totalBytes = map.blocks * map.blockBytes;
    char line[200];
    std::snprintf(line, sizeof line, "%.1f of %.0f KB used (%d of %d blocks of %d B)  ·  largest free run %.1f KB",
                  map.used * map.blockBytes / 1024.0, totalBytes / 1024.0, map.used, map.blocks, map.blockBytes,
                  map.largestFree * map.blockBytes / 1024.0);
    ImGui::TextUnformatted(line);
    const int freeBlocks = map.blocks - map.used;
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
        ImGui::SetTooltip("%s (%s)\nblocks %d-%d: %.1f KB\n%d user%s", run.name, kindName(run.kind), run.first,
                          run.first + run.count - 1, run.count * map.blockBytes / 1024.0, run.users,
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
        formatBytes(size, sizeof size, double(run.count * map.blockBytes));
        monoText(in, size);
        ImGui::TableNextColumn();
        std::snprintf(size, sizeof size, "%d", run.users);
        monoText(in, size);
    }
    ImGui::EndTable();
}

void vram(const MonitorPanelInput &in, MonitorSelection &selection)
{
    screenTabs("vram screens", [&](int s) {
        ImGui::BeginChild("vram", {0, 0});
        note("Hover a block to see its owner; click to outline the sprites using a texture.");
        vramMap(in, in.snapshot.spriteVram[s], selection);
        vramMap(in, in.snapshot.imageTiles[s], selection);
        vramMap(in, in.snapshot.labelTiles[s], selection);
        ImGui::EndChild();
    });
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

void palettes(const MonitorPanelInput &in)
{
    screenTabs("palette screens", [&](int s) {
        ImGui::BeginChild("palettes", {0, 0});
        note("A slot is shared by every texture with exactly the same colours. 8bpp slot 0 is the shared palette of "
             "procedural textures.");
        for (const PaletteBank &bank : in.snapshot.palettes[s])
            paletteBank(in, bank);
        ImGui::EndChild();
    });
}

// --- Memory --------------------------------------------------------------------------------

void memory(const MonitorPanelInput &in)
{
    ImGui::BeginChild("memory", {0, 0});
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
                          Counter::Tweens, Counter::TweenSteps})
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
        ImGui::TableSetupColumn("live / capacity", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn("reserved", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableHeadersRow();
        for (const PoolRow &p : in.snapshot.pools)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(p.scene);
            ImGui::TableNextColumn();
            char text[48];
            std::snprintf(text, sizeof text, "%d / %d", p.active, p.capacity);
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

// --- Time ----------------------------------------------------------------------------------

void timing(const MonitorPanelInput &in)
{
    note("PC microseconds per stage, over the last 4 seconds. They show which stage grows, not whether the DS keeps "
         "60 fps: the DS is much slower, and differently so. Use melonDS for that.");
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
        if (ImGui::BeginTabItem("Overview"))
        {
            ImGui::BeginChild("overview", {0, 0});
            overview(in);
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Sprites"))
        {
            screenTabs("sprite screens", [&](int s) { spritesFor(in, s, selection); });
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("VRAM"))
        {
            vram(in, selection);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Palettes"))
        {
            palettes(in);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Memory"))
        {
            memory(in);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Audio"))
        {
            sound(in);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Time"))
        {
            timing(in);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
    return reset;
}

} // namespace monitor_panels
