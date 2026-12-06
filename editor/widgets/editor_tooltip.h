// Tooltips with tight margins. ImGui gives a tooltip the windows' padding (12 px, roomy for
// panels, too much around a line of text); these push a smaller one while the tooltip
// window begins (it takes the padding then) and pop it straight after. Use them instead of
// ImGui::SetTooltip / ImGui::BeginTooltip everywhere in the editor.

#pragma once

#include "imgui.h"

#include <cmath>
#include <cstdarg>

namespace editor_tooltip {

inline void pushPadding()
{
    const float s = ImGui::GetStyle().FontScaleDpi;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {std::round(7 * s), std::round(5 * s)});
}

// As ImGui::SetTooltip: one formatted text.
inline void text(const char *format, ...) IM_FMTARGS(1);
inline void text(const char *format, ...)
{
    pushPadding();
    va_list args;
    va_start(args, format);
    ImGui::SetTooltipV(format, args);
    va_end(args);
    ImGui::PopStyleVar();
}

// As ImGui::BeginTooltip; end it with ImGui::EndTooltip as usual.
inline bool begin()
{
    pushPadding();
    const bool open = ImGui::BeginTooltip();
    ImGui::PopStyleVar();
    return open;
}

} // namespace editor_tooltip
