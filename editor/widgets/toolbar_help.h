// The help of every toolbar control (the canvas's top bar, the Play bar): one text each. Its tooltip
// shows the name, the shortcut and the text's first sentence; the Docs panel's "Toolbars" page shows
// the whole text (F1 over the control opens it there). Plain C++, tested: no tooltip runs past two
// short lines (docs/editor-plan.md, section 10, U4).

#pragma once

#include <span>
#include <string>
#include <string_view>

struct ToolbarHelpEntry
{
    const char *id;       // what the control passes to toolbarTooltip ("tool.select")
    const char *bar;      // its heading on the Docs page ("Canvas", "Play")
    const char *name;     // "Select"
    const char *shortcut; // "Q", or "" for none
    const char *text;     // full sentences; the first is the tooltip's
};

std::span<const ToolbarHelpEntry> toolbarHelpEntries();
const ToolbarHelpEntry *findToolbarHelp(std::string_view id);

// The text up to and including the first ". " (or all of it).
std::string_view firstSentence(std::string_view text);
// The tooltip's first line: "Select (Q)".
std::string toolbarTipTitle(const ToolbarHelpEntry &e);
// Whether the full text says more than the tooltip.
bool hasMoreHelp(const ToolbarHelpEntry &e);

// The most characters a tooltip line may have (about 36 em at the editor's font).
constexpr size_t TOOLBAR_TIP_LINE_CHARS = 64;
