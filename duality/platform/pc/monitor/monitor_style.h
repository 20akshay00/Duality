// The resource monitor's look: the editor's visual identity (docs/editor-identity.html),
// dark theme. Pink is the top screen and selection, cyan the bottom screen and
// hover, on warm graphite. PC only.

#pragma once

#include "imgui.h"

namespace monitor_style {

// The identity's colours (the page's dark tokens).
constexpr ImU32 rgb(unsigned hex) // 0xRRGGBB -> ImGui's ABGR, opaque
{
    return 0xFF000000u | ((hex & 0xFFu) << 16) | (hex & 0xFF00u) | ((hex >> 16) & 0xFFu);
}
constexpr ImU32 BG = rgb(0x131217), PANEL = rgb(0x1b1a20), RAISED = rgb(0x24222b), SUNK = rgb(0x0f0e12),
                LINE = rgb(0x2f2c37), INK = rgb(0xebe8f1), MUTED = rgb(0xa29dae), FAINT = rgb(0x6f6a7b),
                TOP = rgb(0xff74b0), BOTTOM = rgb(0x57d4e5), OK = rgb(0x79d68c), WARN = rgb(0xf2c55c),
                ERR = rgb(0xff6159);

// The colour for screen 0 (top) or 1 (bottom).
inline ImU32 screenColour(int screen) { return screen == 0 ? TOP : BOTTOM; }

// A share of a capacity: ok, warning from 75 %, error from 100 %. Without a
// capacity: plain ink, or error if the value counts failures and isn't 0.
ImU32 fillColour(int value, int capacity, bool failure = false);

struct Fonts
{
    ImFont *sans = nullptr;     // IBM Plex Sans: labels, text
    ImFont *sansBold = nullptr; // headings
    ImFont *mono = nullptr;     // IBM Plex Mono: numbers, names from code
};

// Colours, sizes (scaled for the display) and fonts, into the current ImGui context.
Fonts apply(float displayScale);

} // namespace monitor_style
