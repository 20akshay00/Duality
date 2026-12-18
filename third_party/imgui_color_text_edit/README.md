# ImGuiColorTextEdit

A text editor widget for Dear ImGui with syntax colouring, by BalazsJako,
https://github.com/BalazsJako/ImGuiColorTextEdit, **MIT licence** (`LICENSE`).

- Version: master at commit ca2f9f1462e3b60e56351bc466acda448c5ea50d (2025-11-24), files
  `TextEditor.cpp` (SHA-1 1d0609041d1e67beb6ba2195166d4c32cea2253f) and `TextEditor.h`
  (SHA-1 a622d48e70515fe44fd5815d14c4038f935ebd76, before the changes below).
- Used by: the editor's Story panel, which edits ink stories (`editor/panels/story/`). PC only, never
  in a ROM. Compiled by `editor.mk` with ImGui's flags (no UBSan, no warnings), like other vendored code.

Local changes (each marked `duality:` in the code):

- `LanguageDefinition::TokenizeCallback` also gets the start of the line being coloured, since ink's
  colours depend on how a line starts. The two built-in languages that set a callback ignore it.
- `TextEditor.h` includes `<cstdint>` (it used `uint8_t` and `uint64_t` without it).
- `TextEditor.h` converted from CRLF to LF line endings (the repository's rule).
