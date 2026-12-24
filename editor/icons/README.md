# The editor's icons

Pixel icons, 16x16 PNG, drawn by the editor at whole multiples of a pixel (1x, 2x ...) and
never smoothed: draw them like a game's sprites (Aseprite works well). The editor reads this
folder when it starts (`editor/widgets/editor_icons`); a new file needs no code change.

| Folder | What | Colours |
|---|---|---|
| `nodes/` | One per node type, named after it: `Sprite2D.png`. A type without a file uses its nearest base's; a game type its engine base's. `Instance.png` marks an instanced scene. | Drawn as they are: the family's colour, plus the ink at 55 % (`#ebe8f1`, alpha 140) for the second tone. |
| `ui/` | Buttons and marks: `script.png`, `eye.png` ... | Masks: white is drawn in the caller's colour (muted, cyan on hover, faint when disabled), 50 % grey as a darker shade of it. |
| `files/` | The FileSystem panel's kinds of file: `folder.png`, `folder_open.png`, `scene.png`, `script.png`, `art.png`, `map.png`, `tileset.png`, `model.png` (a copy of `nodes/MeshInstance3D.png`), `sound.png`, `music.png`, `font.png`, `project.png`, `input.png`, `text.png`, `file.png` (anything else). | Drawn as they are, in the colour of what the file makes: art cyan (2D), maps green, models coral (3D), sounds lavender, fonts and scripts yellow, scenes pink, the rest grey or ink. |

The families (docs/editor-identity.html, section 3), dark theme:

| Family | Colour | Types |
|---|---|---|
| 2D | `#57d4e5` | Node2D, Sprite2D, Camera2D, TileMapLayer ... |
| 3D | `#ff8f5c` | Node3D, Camera3D, MeshInstance3D, DirectionalLight3D, Skeleton3D, BoneAttachment3D, Sky3D, Sprite3D, AnimatedSprite3D, AnimationPlayer (it poses 3D skeletons) |
| Physics | `#a7e06a` | bodies, areas, raycasts |
| GUI | `#f2c55c` | Control, Button, Label, CanvasLayer |
| Audio | `#b99cff` | AudioStreamPlayer, AudioStreamPlayer2D, AudioStreamPlayer3D (copies of the first, so all three read as sound) |
| Plain | `#a29dae` | Node, instances |
