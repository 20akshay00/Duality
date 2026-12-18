// The Story panel's text editor (ImGuiColorTextEdit, third_party/imgui_color_text_edit/) set up for
// ink: colours from inkTokens (ink_tokens.h) in the editor's palette. The widget finds // and /* */
// comments itself, across lines.

#pragma once

#include "third_party/imgui_color_text_edit/TextEditor.h"

TextEditor::LanguageDefinition inkLanguage();
// Headers cyan, choice marks pink, diverts lavender, logic amber, tags green, markup and comments
// faint, on the editor's sunk background.
TextEditor::Palette inkPalette();
