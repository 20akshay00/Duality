// The tooltip of a toolbar control, from its entry in toolbar_help.h: the name and shortcut, a faint
// "F1: more" when the Docs page says more, then the first sentence. Call it right after the control's
// item. While the control is hovered, F1 opens its help (hoveredToolbarHelp).

#pragma once

#include "imgui.h"

// `delay`: ImGui's hover flags for when the tooltip shows (the hover that F1 sees needs none).
void toolbarTooltip(const char *helpId, ImGuiHoveredFlags delay = ImGuiHoveredFlags_None);

// The help id of the control hovered this frame or the last (F1 runs before the bar is drawn); else null.
const char *hoveredToolbarHelp();
