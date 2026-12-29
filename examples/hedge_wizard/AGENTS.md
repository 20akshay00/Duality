# wizard (3D-20's game)

The game's design and state: docs/3d-plan.md, 3D-20, "The new game". Why the art is made the way it is
(every pitfall found): docs/baked-3d-art.md, "The cartoony look". This note is the how: read it, then only
the script you copy from.

## Making art

All art is made by Python scripts run in Blender, never by hand, so it can be remade and changed by
editing numbers. Blender 4.4, whose program is `blender.exe` in its install folder (the path below is Windows' usual one).
From `models/`, in bash:

    "/c/Program Files/Blender Foundation/Blender 4.4/blender.exe" --background --factory-startup \
        --python NAME_blender.py -- NAME.glb [mood] > log.txt 2>&1; grep "NAME:" log.txt

A level bakes in about 15 seconds. Each script prints its counts as `NAME: ...` lines and stops on a
budget it breaks. It also writes `NAME_cycles.png`: Cycles' picture from the game's view at 256 x 192.
Look at that before building the game. Cycles' noise and the texture packing differ between runs, so
outputs never match byte for byte.

| To make | Copy | Light | Texture | Notes |
|---|---|---|---|---|
| A level (an area, a set piece) | `models/clearing_blender.py` | baked by Cycles, unlit on the DS | one 512 x 512, Compressed4x4 (96 KB), `NAME.import.json` as clearing's | layout only in the script; pieces from the kit below |
| A prop placed anywhere or moving | `models/brambles_blender.py` | a fixed fall-off in vertex colours | small, own picture | add a StaticBody3D in the scene if solid |
| A character | `models/wizard_blender.py` | its folds baked (white sky), the scene's DirectionalLight3D lights it | 128 x 128, Palette256 | each part follows one bone, weight 1; `wizard.import.json` for animation rate, play-once, markers; `materials/wizard/` for the polygon ID under shadows |
| A sky for an area or mood | `models/sky_blender.py` | rendered panorama | 1024 x 256, Compressed4x4 | the sky's material needs `"fog": false` |
| Grass tufts, vines | `level_cards.py` (in a level script) | baked into vertex colours | 64 x 64 or 32 x 128, Palette16 | one cards model per level |
| A particle effect | `effects/motes.effect.json`, `effects/fire.effect.json` | | `art/particle_glow` | on a BoneAttachment3D to come from a prop |
| A sound | `sounds/make_sounds.py` | | | |

A scene uses a model by its file name: `{ "name": "Clearing", "instance": "clearing", "parent": "." }`.

## The kit (models/)

Read these lines, not the modules. A new kind of piece that a second level could use goes into
`level_shapes.py`, not into one level's script.

- `lighting.py`: the sun (azimuth 125, elevation 42) and the mood's shade; `add_bake_light(scene, mood)`.
  The scene's DirectionalLight3D must match it (`"rotation": [-42, -145, 0]`).
- `style_materials.py`: `PALETTES` (one per mood: "day", "mystic"; a new mood is a new entry plus its light
  in lighting.py), `level_materials(mood, path_mask)` -> grass, cliff, rock, stone, leaf (+ crystal),
  `UV_WEIGHT`.
- `shader_nodes.py`: `math_node`, `ramp_node`, `mix_colour`, `steps_ramp`, `noise_node`, `separate`,
  `new_material`, `bump`.
- `level_shapes.py`: `Level(materials)` holds the parts and the collision mesh (`collide_box`,
  `collide_ramp`, `collide_faces`); pieces `column`, `stone_step`, `boulder`, `leaf_clump`,
  `crystal_cluster`, `floating_rock`; helpers `jagged_edge` (grass lip + cliff round an outline),
  `outline_normals`, `face_towards`, `roughen`, `inside`, `ground_height_at`, `split_materials`.
- `level_cards.py`: `draw_image`, `tuft_picture`, `vine_picture`, `card`, `cutout_material`,
  `bake_card_light`, `card_material`.
- `level_bake.py`, called in this order: `join_and_unwrap`, `share_texture`, `bake_level`, (cards'
  light), `preview_render`, `show_baked`, `collision_object`, `check_collision`, `export_glb`.

## The style, in numbers

- Chunky, faceted shapes, few of them; a big-headed hero about 1 m tall.
- Colour in big flat patches: hard-stepped ramps over noise of scale 0.3-1.5, never fine noise.
- The strongest channel of any colour is at most 0.5, or the sun clips it to white.
- Warm sun (1.0, 0.80, 0.55) and teal shade. Faces whose normal has z over 0.75 take the grass colours.
- Glows are emission. The night's glowing lines are 1-2 texels wide.
- Leaves have back faces too.
- Texture by what the camera sees: walked-on ground gets weight 1, cliffs 0.6, undersides 0.2.

## Budgets for one area, checked on the DS

- About 1000 polygons for the level, about 70 for its cards, 128 for the sky and 160 for the wizard.
- Texture memory: 96 KB for the level, 96 KB for the sky, 16 KB for the wizard, 4 KB for the cards.
- At most 48 collision triangles near a body (`check_collision` stops the script past that). No
  collision wall at the rim: it pulls the camera in.
- 60 fps: record a walk (`replays/`), `build REPLAY=replays/NAME.txt`, and someone reads the worst
  second in melonDS. Two fires at once cost about 2 ms.

## Seeing it without a window

`build pc`, then `build\pc\hedge_wizard.exe --mute --input replays\NAME.txt --frames N --capture F1,F2 PATH`
saves both screens with no window. Show the person one capture, and say that it was seen on the
PC only.
