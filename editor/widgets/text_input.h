// ImGui's text field on a std::string (ImGui's own takes a fixed char buffer):
// the string grows as the text does, through ImGui's resize callback.

#pragma once

#include "imgui.h"

#include <string>

namespace text_input_detail {
inline int resize(ImGuiInputTextCallbackData *data)
{
    if (data->EventFlag == ImGuiInputTextFlags_CallbackResize)
    {
        auto *text = static_cast<std::string *>(data->UserData);
        text->resize(size_t(data->BufTextLen));
        data->Buf = text->data();
    }
    return 0;
}
} // namespace text_input_detail

// True when the text changed (or, with ImGuiInputTextFlags_EnterReturnsTrue, on Enter).
inline bool textInput(const char *label, std::string &text, ImGuiInputTextFlags flags = 0, const char *hint = nullptr)
{
    flags |= ImGuiInputTextFlags_CallbackResize;
    return hint ? ImGui::InputTextWithHint(label, hint, text.data(), text.capacity() + 1, flags,
                                           text_input_detail::resize, &text)
                : ImGui::InputText(label, text.data(), text.capacity() + 1, flags, text_input_detail::resize, &text);
}
