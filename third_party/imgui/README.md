# Dear ImGui

Immediate-mode GUI library by Omar Cornut and contributors, https://github.com/ocornut/imgui,
**MIT licence** (`LICENSE.txt`).

- Version: 1.93.0, docking branch: tag `v1.93.0-docking` (commit
  4e02e84cbb85d48881388e7090c2dfa1708c02a1), from
  https://github.com/ocornut/imgui/archive/refs/tags/v1.93.0-docking.tar.gz
  (SHA-256 746c265540bd3aa109570f29492ef4d8f5b421dd9fd0049c35ca35f21496f1a5).
- Files: the library's sources and headers from the archive's root, and two backends in
  `backends/`: `imgui_impl_sdl3` (window, input) and `imgui_impl_sdlrenderer3` (drawing with
  SDL_Renderer). The demo, examples, docs, other backends and `misc/` are left out.
- Used by: the PC host's resource monitor (F4, `duality/pc_tools/monitor/`), and later the
  editor (docs/editor-plan.md, section 7). PC only, never in a ROM. Compiled by `duality.mk`
  with its own flags (no UBSan, no warnings), like other vendored code.

Modified in two places, each marked `duality:`. `ImGui::CloseButton` (imgui_widgets.cpp) draws
its cross as pixel blocks, to match the editor's pixel icons. `ImGuiStyle::TooltipPadding`
(imgui.h, its default and `ScaleAllSizes` in imgui.cpp) is the padding `BeginTooltipEx` gives
every tooltip and drag preview, instead of the windows' padding. To update, replace these files
with a newer docking release's, redo those changes, and update the version, commit and hash above.
