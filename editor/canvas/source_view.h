// drawSource: the Source tab of a scene: its file as Save writes it, read-only, with
// line numbers and colours (json_tokens.h): keys cyan, numbers and true / false / null
// lavender, punctuation faint, comments muted. A Copy button puts the whole text on the
// clipboard. Only the lines in view are laid out (ImGuiListClipper).

#pragma once

#include "imgui.h"

#include <string>

void drawSource(const std::string &text, const std::string &path, ImFont *mono);
