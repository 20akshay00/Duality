// Pixel art drawn sharp. ImGui's SDL renderer backend samples every image smoothly
// (linear) unless a draw command asks otherwise, whatever scale mode the texture has;
// zoomed pixel art then blurs. Draw it between these: the backend samples the textures
// drawn in between nearest-pixel, then goes back to smooth (the fonts want that).

#pragma once

#include "imgui.h"

inline void beginPixelSampling(ImDrawList *draw)
{
    if (ImDrawCallback nearest = ImGui::GetPlatformIO().DrawCallback_SetSamplerNearest)
        draw->AddCallback(nearest, nullptr);
}

inline void endPixelSampling(ImDrawList *draw)
{
    if (ImDrawCallback linear = ImGui::GetPlatformIO().DrawCallback_SetSamplerLinear)
        draw->AddCallback(linear, nullptr);
}
