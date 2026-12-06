# asset_pipeline

The PC side of making a game: the files a person edits (project.json, scenes, input.json, import
settings, chip sounds) as data, and the converters that turn a game's folders into what the DS loads.
PC only: `duality.mk` leaves the folder out of every ROM. Its users: `tools/dlscene` (the build),
`tools/dlproject`, `tools/dlscript`, `tools/dldoc`, the editor, the PC host's scene reloading
(`duality/pc_tools/`) and the tests (`tests/asset_pipeline/`, not split).

## Layers, lowest first (`ORDERS` in `tools/check_layers.py`)

- `project/`: project.json (`project_file.h`, start here), its screen plan and VRAM recipe, input.json
  and its converter, and `color_text.h` (colors as every file here writes them).
- `source_code/`: reads a game's C++ headers: `script_scanner.h` (what a class registers, for dlscript
  and the editor), `doc_extractor.h` (`///` comments -> docs.json).
- `art/`: Aseprite and PNG -> 2D textures (`art_converter.h`) and 3D ones (`texture_3d_converter.h`).
  docs/art.html.
- `sound/`: the soundbank, streams (IMA-ADPCM), chip sounds and their presets. docs/sound.html.
- `fonts/` (docs/text.html), `maps/` (Tiled; docs/tilemaps.html), `models/` (glTF and materials;
  docs/3d.html).
- `scenes/`: scene JSON -> the binary the DS loads (`scene_converter.h`), checked against the
  registry; `scene_file.h`, the canonical scene text; configuration warnings.

`sound/`, `fonts/`, `maps/` and `models/` don't include each other.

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
