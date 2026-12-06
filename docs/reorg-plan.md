# Reorganisation plan

Folders split by subsystem, includes pointing one way, a short CLAUDE.md per large folder. Rules:
CLAUDE.md "Keeping it navigable"; enforcement: `tools/check_layers.py`. Done: the steps below are the record.

## Status

| Step | Folder | Done |
|---|---|---|
| 1 | `core/math` -> `scalar/`, `linalg/`, `geometry/` | f4e1fd4 |
| 2 | `tools/check_layers.py`, rules in CLAUDE.md | 3c5bc90 |
| 3 | `platform/pc` -> `ds_display/`, `ds_sound/`; new layer `pc_tools/` | b4dc5a4 |
| 4 | `render/` -> `text/`, `textures/`, `2d/`, `3d/`; texture formats to `platform/` | 35d7750 |
| 5 | `nodes/2d` -> `canvas/`, `physics/`, `effects/` | 8bef75a |
| 6 | `duality/tools` -> `asset_pipeline/` (`project/`, `source_code/`, `art/`, `sound/`, `fonts/`, `maps/`, `models/`, `scenes/`) | 99e9f85 |
| 6b | Thin `tools/dlscene/main.cpp` (its logic into `asset_pipeline/`, one `make...Cpp` per run) | 2167fa6 |
| 7 | `editor/document` -> `scene_queries/`, `undo/`, `tree_edits/`, `value_edits/`, `open_scenes/` | a231223 |
| 8 | `editor/app`, `editor/panels` -> new `widgets/`, `output_log/`; `panels/scene/`, `assets/`, `output/`; editor `ORDERS` | d688889 |
| 9 | `editor/project` -> `game_folder/`, `node_types/`, `builds/`; `editor/canvas` -> `preview/`, `source_tab/`, `view_2d/`, `view_3d/` | f110da5 |
| 10 | Wrap-up: `geometry.h` -> `circle.h`; tests for unused API; folder limit fails | (this commit) |

## Steps

3. **platform/pc** (26 files). Clears most of `ALLOWED`: the PC host's tooling (`monitor/`, `scene_files`,
   F2/F5 in `platform.cpp`, the mixer's use of `audio/`) reads layers above platform. Likely a host layer
   above nodes; the platform's model of the DS 3D engines (geometry/rendering engine, clipper, sampler,
   display emulator) a subfolder of its own.
4. **render/** (51). 2D / 3D / text. Whether `texel_format` and `texture_memory` belong in `platform/`
   (clears the last `ALLOWED` entries).
5. **nodes/2d** (50). Physics bodies and shapes; screen effects.
6. **duality/tools** (61). The converters and `dlscene`, PC-only. Its name clashes with the repo's `tools/`
   (programs and scripts): give it a specific one (it is the conversion library the programs, the editor
   and the tests share). `tools/dlscene/main.cpp` is 914 lines: move its logic into the library, where it
   can be tested, leaving a thin entry point like the other programs'. Split off as 6b (owner's
   choice: one session each).
7. **editor/document** (56). Plain C++, tested: the scene file, commands.
8.-9. **The rest of the editor**, two folders per session.
10. **Wrap-up**: rename `core/math/geometry/geometry.h` (generic name); look for merges across the tree;
    a dead-code sweep (unused functions, files, types); `ALLOWED` should be empty; decide whether the
    folder-size warning becomes a failure.

## Each step

1. `python3 tools/check_layers.py --graph FOLDER` and the headers' top comments; no broad reading.
2. Propose the split (and any merges) to the owner before moving anything.
3. `git mv`, rewrite paths over `git grep -l`, re-sort include blocks, fix the includes that relied on
   another header pulling them in.
4. Update `ORDERS` / `ALLOWED` in `tools/check_layers.py`, the CLAUDE.md map, and docs paths.
5. Tests, one DS and one PC build, the editor build. The owner's launcher (`../launcher`, its own repo)
   includes engine headers: rewrite its paths too and build it (it is private: never copy from it into duality). Write the folder's CLAUDE.md. Commit; mark it here.

## Step 10 findings

- `ALLOWED` was already empty; no folder over the limit (largest: `nodes/gui`, 24). The size limit is now
  a failure, not a warning.
- No merges: each small header with one user (`core/preprocessor.h`, `nodes/tree/raw_three_d_registers.h`,
  `audio/recording.h`, `core/math/geometry/plane.h`) has a specific name and a documented idea.
- Unused public API, kept and now tested: `AABB::intersects`, `grow`; `Plane::fromPoints`,
  `fromNormalAndPoint`; `Transform3D::translatedLocal`; `TileData::customFx12`; `sprite_palettes::screenTint`.
- Unused internal functions, kept on the owner's choice:
  `isRecordingFile` (asset_pipeline/sound), `Range::moveSteps` (Slider repeats its logic),
  `Keyboard::highlightedKey`, `imageTileCount`, `LinkServer::wifiStatus`,
  `GeometryEngine::projectionMatrix` (PC model), `ScreenPlan::layerWith`, `TileSet::customDataAt`,
  `OutputLog::errorsSince`, `ProblemsPanel::clearAll`, `ProjectAssets::hasGameTypes` (its member is written,
  never read). Found by a script: names declared in a header that occur only at their declaration and
  definition.
