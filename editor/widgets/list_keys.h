// claimListKeys: a list dialog (add node, instance a scene, command palette, quick open)
// moves its highlight with Up / Down. ImGui's keyboard navigation would also act on
// them and move the focus; a dialog that owns the keys this frame keeps them to itself.
// Call it inside the dialog's window, each frame it is open.

#pragma once

#include "imgui.h"
#include "imgui_internal.h" // SetKeyOwner

inline void claimListKeys()
{
    const ImGuiID owner = ImGui::GetID("##list keys");
    for (ImGuiKey key : {ImGuiKey_UpArrow, ImGuiKey_DownArrow, ImGuiKey_PageUp, ImGuiKey_PageDown})
        ImGui::SetKeyOwner(key, owner);
}
