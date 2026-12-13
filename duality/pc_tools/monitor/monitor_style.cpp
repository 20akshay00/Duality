#include "duality/pc_tools/monitor/monitor_style.h"

#include <cstdio>

namespace {

// The fonts, compiled into the program (third_party/ibm-plex). #embed (C23, and a
// GCC/Clang extension in C++) expands to the file's bytes as a list of integers.
const unsigned char PLEX_SANS[] = {
#embed "../../../third_party/ibm-plex/IBMPlexSans-Regular.ttf"
};
const unsigned char PLEX_SANS_BOLD[] = {
#embed "../../../third_party/ibm-plex/IBMPlexSans-SemiBold.ttf"
};
const unsigned char PLEX_MONO[] = {
#embed "../../../third_party/ibm-plex/IBMPlexMono-Regular.ttf"
};

constexpr float FONT_SIZE = 15.0f; // logical pixels

ImFont *addFont(const unsigned char *bytes, int size, const char *name)
{
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false; // static data: ImGui must not free it
    snprintf(config.Name, sizeof config.Name, "%s", name);
    // ImGui only reads the data; the parameter isn't const for historical reasons.
    return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(const_cast<unsigned char *>(bytes), size, FONT_SIZE, &config);
}

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

ImVec4 withAlpha(ImU32 c, float alpha)
{
    ImVec4 v = colour(c);
    v.w = alpha;
    return v;
}

// `c` at `alpha` over the panel, mixed once into a solid colour: the same on a panel as withAlpha, but
// buttons and fields drawn over the 3D view's picture don't let a bright sky through.
ImVec4 solidOnPanel(ImU32 c, float alpha)
{
    const ImVec4 top = colour(c), under = colour(monitor_style::PANEL);
    return {under.x + (top.x - under.x) * alpha, under.y + (top.y - under.y) * alpha,
            under.z + (top.z - under.z) * alpha, 1.0f};
}

} // namespace

namespace monitor_style {

ImU32 fillColour(int value, int capacity, bool failure)
{
    if (capacity <= 0)
        return failure && value > 0 ? ERR : INK;
    return value >= capacity ? ERR : value * 4 >= capacity * 3 ? WARN : OK;
}

Fonts apply(float displayScale)
{
    ImGuiStyle &style = ImGui::GetStyle();
    style = ImGuiStyle();
    // The identity's 4 px grid and small radii.
    style.WindowPadding = {12, 12};
    style.TooltipPadding = {7, 5}; // every tooltip and drag preview: a line or two of text
    style.FramePadding = {8, 4};
    style.ItemSpacing = {8, 4};
    style.ItemInnerSpacing = {4, 4};
    style.CellPadding = {6, 2};
    style.WindowRounding = 0;
    style.FrameRounding = 3;
    style.TabRounding = 3;
    style.GrabRounding = 3;
    style.ScrollbarRounding = 3;
    style.WindowBorderSize = 0;
    style.TabBarBorderSize = 1;
    style.TabBarOverlineSize = 2;
    style.ScaleAllSizes(displayScale);
    style.FontScaleDpi = displayScale;

    ImVec4 *c = style.Colors;
    c[ImGuiCol_Text] = colour(INK);
    c[ImGuiCol_TextDisabled] = colour(FAINT);
    c[ImGuiCol_WindowBg] = colour(PANEL);
    c[ImGuiCol_ChildBg] = colour(PANEL);
    c[ImGuiCol_PopupBg] = colour(RAISED);
    c[ImGuiCol_Border] = colour(LINE);
    c[ImGuiCol_FrameBg] = colour(SUNK);
    c[ImGuiCol_FrameBgHovered] = solidOnPanel(BOTTOM, 0.14f);
    c[ImGuiCol_FrameBgActive] = solidOnPanel(TOP, 0.14f);
    c[ImGuiCol_TitleBg] = colour(BG);
    c[ImGuiCol_TitleBgActive] = colour(BG);
    c[ImGuiCol_MenuBarBg] = colour(BG);
    c[ImGuiCol_ScrollbarBg] = colour(PANEL);
    c[ImGuiCol_ScrollbarGrab] = colour(LINE);
    c[ImGuiCol_ScrollbarGrabHovered] = colour(FAINT);
    c[ImGuiCol_ScrollbarGrabActive] = colour(MUTED);
    c[ImGuiCol_CheckMark] = colour(TOP);
    c[ImGuiCol_Button] = colour(RAISED);
    c[ImGuiCol_ButtonHovered] = solidOnPanel(BOTTOM, 0.20f);
    c[ImGuiCol_ButtonActive] = solidOnPanel(TOP, 0.30f);
    c[ImGuiCol_Header] = withAlpha(TOP, 0.18f); // selected rows
    c[ImGuiCol_HeaderHovered] = withAlpha(BOTTOM, 0.14f);
    c[ImGuiCol_HeaderActive] = withAlpha(TOP, 0.26f);
    c[ImGuiCol_Separator] = colour(LINE);
    // Tabs: unselected ones flat on the panel, the selected one raised with a
    // pink overline (or the screen's colour, for a screen's tab).
    c[ImGuiCol_Tab] = colour(PANEL);
    c[ImGuiCol_TabHovered] = withAlpha(BOTTOM, 0.16f);
    c[ImGuiCol_TabSelected] = colour(RAISED);
    c[ImGuiCol_TabSelectedOverline] = colour(TOP);
    c[ImGuiCol_TabDimmed] = colour(PANEL);
    c[ImGuiCol_TabDimmedSelected] = colour(RAISED);
    c[ImGuiCol_TabDimmedSelectedOverline] = colour(LINE); // pink only on the focused panel's tab
    c[ImGuiCol_PlotLines] = colour(BOTTOM);
    c[ImGuiCol_PlotLinesHovered] = colour(TOP);
    c[ImGuiCol_PlotHistogram] = colour(BOTTOM);
    c[ImGuiCol_PlotHistogramHovered] = colour(TOP);
    c[ImGuiCol_TableHeaderBg] = colour(BG);
    c[ImGuiCol_TableBorderStrong] = colour(LINE);
    c[ImGuiCol_TableBorderLight] = colour(LINE);
    c[ImGuiCol_TableRowBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableRowBgAlt] = withAlpha(INK, 0.025f);
    c[ImGuiCol_TextSelectedBg] = withAlpha(TOP, 0.30f);
    c[ImGuiCol_NavCursor] = colour(TOP);

    // Called again for another scale: the fonts are there already (ImGui sizes them by
    // FontScaleDpi when drawing).
    Fonts fonts;
    ImFontAtlas *atlas = ImGui::GetIO().Fonts;
    if (atlas->Fonts.Size >= 3)
    {
        fonts.sans = atlas->Fonts[0];
        fonts.sansBold = atlas->Fonts[1];
        fonts.mono = atlas->Fonts[2];
        return fonts;
    }
    fonts.sans = addFont(PLEX_SANS, int(sizeof PLEX_SANS), "IBM Plex Sans");
    fonts.sansBold = addFont(PLEX_SANS_BOLD, int(sizeof PLEX_SANS_BOLD), "IBM Plex Sans SemiBold");
    fonts.mono = addFont(PLEX_MONO, int(sizeof PLEX_MONO), "IBM Plex Mono");
    ImGui::GetIO().FontDefault = fonts.sans;
    return fonts;
}

} // namespace monitor_style
