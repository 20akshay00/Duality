# asset_pipeline

The PC side of making a game: the files a person edits (project.json, scenes, input.json, import
settings, chip sounds) as data, and the converters that turn a game's folders into what the DS loads.
PC only: `duality.mk` leaves the folder out of every ROM. Its users: `tools/dlscene` (the build),
`tools/dlproject`, `tools/dlscript`, `tools/dldoc`, the editor, the PC host's scene reloading
(`duality/pc_tools/`) and the tests (`tests/asset_pipeline/`: `scenes/` and `project/` in their
own folders, the rest loose).

## Layers, lowest first (`ORDERS` in `tools/check_layers.py`)

- `project/`: project.json (`project_file.h`, start here), its engine limits (`engine_limits_table.h`:
  ranges, DS costs and help for the macros in `core/memory/engine_limits.h`), its screen plan and VRAM recipe, input.json
  and its converter, `color_text.h` (colors as every file here writes them), `generated_cpp.h` and
  `text_file.h` (shared by the folder runs below), `utf8_path.h` (a UTF-8 string as a filesystem path:
  open every file through it, or non-ASCII names break on Windows).
- `tables/`: a game's data/ folder, its data tables (`data_table_file.h`, `data_folder.h`: references
  between tables, the items table's columns and the flags table's `start` checked) -> tables.h and tables.cpp
  (`tables_converter.h`). The build runs it as dltables, dlscene linked without the game's sources,
  because those include tables.h.
- `stories/`: a game's dialogue/ folder made ready for inklecate (`story_sources.h`): copied with the
  engine's item and flag functions declared, ink's item and flag names checked against data/items.json
  and data/flags.json. dlscene and the
  editor's Story panel both run it.
- `source_code/`: reads a game's C++ headers: `script_scanner.h` (what a class registers, for dlscript
  and the editor), `doc_extractor.h` (`///` comments -> docs.json).
- `art/`: Aseprite and PNG -> 2D textures (`art_converter.h`) and 3D ones (`texture_3d_converter.h`).
  docs/learning/art.html.
- `sound/`: the soundbank, streams (IMA-ADPCM), chip sounds and their presets. docs/learning/sound.html.
- `fonts/` (docs/learning/text.html; `markup_baker.h`: RichTextLabel markup, also linked into dlstory), `maps/` (Tiled; docs/learning/tilemaps.html), `models/` (glTF, materials and particle effects;
  docs/learning/3d.html).
- `strings/`: strings.csv -> the ROM's string tables (`string_table_builder.h`), the language files the
  engine's `translation/` reads. Text everywhere goes through `fonts/latin1_text.h` (UTF-8 to the fonts'
  Latin-1) before markup is baked.
- `navigation/`: the navigation bake (`navigation_baker.h`): a NavigationRegion3D's grid from the static
  bodies around it, through the engine's own physics; the scene run and the editor call it.
- `scenes/`: scene JSON -> the binary the DS loads (`scene_converter.h`), checked against the
  registry; `scene_file.h`, the canonical scene text; configuration warnings; keyframe animations
  (`keyframe_converter.h`: here because their values are checked against the registry).

`sound/`, `fonts/`, `maps/` and `models/` don't include each other.

## The build's runs

dlscene runs once per kind of asset; each run is one `make...Cpp` function here that finds the files,
converts them, checks names across them and returns a `GeneratedCpp` (the .cpp text or the errors).
dlscene only parses flags, prints and writes, so a run's checks are tested by calling it. Most runs sit
in their converter; the sound run (`sound/sound_folder.h`) and the scene run (`scenes/scene_folder.h`:
scenes, fonts, START_SCENE) have files of their own. Runs are independent except one: the scene run's
budgets (`scenes/scene_budget.h`) read the sizes the model run leaves in build/models.costs.json
(`project/asset_costs.h`), so `duality.mk` runs it after the model run.

## Invariants

- The art, font, map and model converters each have a `runtime_*` twin (`art/runtime_texture.h`,
  `maps/runtime_maps.h`, ...) that converts in memory for the editor instead of writing a generated
  .cpp. The twin calls the converter, so both give the same data: change the converter, not the twin.
- Every tool writes a scene through `scene_file.h`, so identical data gives identical text and a diff
  shows only real changes.
- A third-party library's implementation is compiled once, in `art/art_libraries.cpp` or
  `sound/sound_libraries.cpp`; other files include its header only.
- A new PC-only folder must also go in the dldoc skip lists (`tools/dldoc/main.cpp`,
  `tests/dldoc/test_declaration_reader.cpp`).
