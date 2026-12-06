// Asset drags: what the FileSystem panel hands to the canvas, the scene tree and the
// inspector while a file is dragged. The payload is the asset's name as scenes write it
// ("characters/robot"); its ImGui payload type says what it is.

#pragma once

#include "imgui.h"

#include <cstring>
#include <optional>
#include <string>

namespace asset_drag {

// Payload types (ImGui allows 32 characters).
inline constexpr const char *TEXTURE = "DL_TEXTURE"; // art/
inline constexpr const char *SCENE = "DL_SCENE";     // scenes/, and a map's scene
inline constexpr const char *SOUND = "DL_SOUND";     // sounds/
inline constexpr const char *FONT = "DL_FONT";       // fonts/
inline constexpr const char *MODEL = "DL_MODEL";     // models/: the model's scene (3D: the 3D view takes it)

// Starts the drag of `name` as `type` from the last item (call after it); shows `label`.
inline void source(const char *type, const std::string &name, const std::string &label)
{
    if (!ImGui::BeginDragDropSource())
        return;
    ImGui::SetDragDropPayload(type, name.c_str(), name.size() + 1);
    ImGui::TextUnformatted(label.c_str());
    ImGui::EndDragDropSource();
}

// Inside BeginDragDropTarget: the name dropped as `type`, on the frame it's dropped.
inline std::optional<std::string> accept(const char *type, ImGuiDragDropFlags flags = 0)
{
    const ImGuiPayload *p = ImGui::AcceptDragDropPayload(type, flags);
    if (!p || !p->IsDelivery() || p->DataSize < 1)
        return std::nullopt;
    const char *text = static_cast<const char *>(p->Data);
    return std::string(text, strnlen(text, size_t(p->DataSize)));
}

} // namespace asset_drag
