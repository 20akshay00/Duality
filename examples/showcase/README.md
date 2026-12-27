# Hinge: a showcase

A mock game that shows what the DS's two screens and its 2D hardware can do together, through
duality's compositor (docs/learning/compositor.html). A hub and its vignettes:

| Scene | Screens | What it shows |
|---|---|---|
| Title (`title`) | top | A neon floor in perspective, flying forward forever (`PerspectiveEffect` with `repeat`: "mode 7", one floor row per line); the name waving line by line (`WaveEffect` on the text); everything trailing (`ScreenEnvironment`'s `echo`: display capture). |
| Menu (`menu`) | bottom | Buttons over rippling water (`WaveEffect` on the back layer). Each vignette opens with a different transition: an iris, a slide, a slide that changes both screens. |
| Lantern (`lantern`) | both, one world | A dark cave across both screens (both dimmed). The wanderer's lantern is an ellipse window (`ScreenWindow`) that follows them across the hinge; fireflies' lights are sprites drawn as the sprite window, which reveal runes on a layer that shows nowhere else. D-pad, or tap the bottom screen, to walk. Blow into the microphone: the lantern gutters (PC host: hold M). Hold A to record your voice (up to two seconds), B to hear it back with a cave echo. |
| Mirror (`mirror`) | both, one world | The hinge is a waterline: the bottom screen shows the top's landscape upside down (a background scaled -1: rotation layers), rippling, under a translucent sheen (`modulate`'s alpha), with a translucent reflection of the boat. X turns the world over (the screens swap, sliding across the hinge). |
| Drift (`drift` + `radar`) | one scene per screen | A race track in perspective on top (`PerspectiveEffect`, the camera behind the car; R boosts and smears everything with the echo); below, a round radar (an ellipse window) where the whole track turns and scales around the car. Two scene trees, one car (`source/track.h`). X swaps the screens. |

| Paint (`paint`) | both, one canvas | Draw with the stylus below; the same picture is the ground above, in perspective, fogging into a sunset. The scene's screen plan makes BG2 a Bitmap layer; the picture is a `CanvasTexture` shown by two Background2Ds (flat below, a `PerspectiveEffect` above), the sky a `GradientEffect`. D-pad: colour and brush size; X clears. |
| Swarm (`swarm`) | top (the menu stays below) | 2D drawn through the 3D engine (docs/learning/3d.html, 5g): 300 motes, each tinted, see-through and turning, circle a turning box. As hardware sprites that would need 300 palette copies, alphas and rotation matrices and 300 of 128 sprites; their `drawAs` is Auto, so they become quads. The scene uses the "3D" VRAM recipe and gives BG0 to 3D. X: hardware sprites only, to compare. A: a flash brighter than white (overbright `modulate`). |
| Talk (`talk`, `talk_box`) | both | The dialogue views copied from duality's `templates/dialogue/` (not on the hub's menu yet: `run talk`): a `DialogueRunner` plays `dialogue/talk.ink`; a `SpeechBubble` over a box walking in 3D shows the box's lines, sized to each; the `DialogueBox` below shows the Guide's lines with name and portrait, and the choices as buttons. "A potion, please." puts a potion in the Satchel scene's bag (ink's `give_item`). A: next, Up/Down + A or a tap: choose. |

Start (or Select) goes back to the hub from anywhere. L switches between English and French, in the
hub and in Talk (`strings.csv`: the labels' text is a key of it; `dialogue/talk.fr.ink`, the story in
French). `replays/talk_language.txt` switches there and back.

Skim (`skim`, bottom screen) is not in the hub: start it with `run pc skim` or `build START_SCENE=skim`.
A stone on a pond, moved by stylus gestures (`input::Gestures`, through a full-screen Control's
`guiInput` signal): drag it, flick it to send it sliding, tap to drop it, double tap to bring it back,
long press to change its colour. The top line reports each gesture with its numbers, for tuning the
thresholds in `input.json`'s `"gestures"`. `replays/skim_gestures.txt` gives it one of each.

Shelf (`shelf`, bottom screen) is not in the hub either: `run pc shelf` or `build START_SCENE=shelf`.
A list of 20 items in a `ScrollContainer` (a `VBoxContainer`) and a grid of 24 cells in pages of six
rows (a `GridContainer`, `pageSnap`). Only items that fit whole in a box are drawn. The d-pad moves the
focus onto hidden ones and the list scrolls to them; a drag or flick scrolls; A or a tap presses.
`replays/shelf_scroll.txt` walks, drags, taps and flicks.

Nightwalk (`nightwalk`, bottom screen) is not in the hub: `run pc nightwalk` or `build START_SCENE=nightwalk`.
X pauses: the root's `processMode` is `Always`, the world's `Pausable`, the menu's `WhenPaused`. The menu's
Speed button runs the world at a half or a quarter speed, and B outside the menu is a hit-stop of 20 frames.
`replays/nightwalk_pause.txt` pauses for 60 frames; the world then ends as it does without the pause, 60
frames later.

Satchel (`satchel`, bottom screen) is not in the hub: `run pc satchel` or `build START_SCENE=satchel`.
An `ItemBag` filled from the kinds in `data/items.json`: A picks up a potion (at most 9), X the old key (at
most 1), Y a pebble, B drinks a potion. L saves the bag in its own slot, R loads it back.
`replays/satchel_save_load.txt` saves, changes the bag and loads it again.

In `talk`, the story counts the potions asked for in a flag (`data/flags.json`, F15). X saves it with the
satchel's bag and Y loads it back. `replays/talk_flags.txt` asks, saves, asks again and loads: the talk
node's `potionsAsked` reads 1.

Encounter (`encounter`, bottom screen) is not in the hub either: `run pc encounter`. A takes a step,
which meets a monster drawn by weight from the area's row of `data/areas.json`, or nothing; the
monster leaves loot drawn from its row of `data/monsters.json`. R changes the area. In play each run
differs; `replays/encounter_steps.txt` meets the same monsters every time.

Quarry (`quarry`, top screen) is not in the hub: `run pc quarry` or `build START_SCENE=quarry`. The map has
spikes and water whose shapes are marked `area` in Tiled, so they block nothing and tell the miner's
`Area2D` (`tilesEntered`). The slimes find the end of their platform with a `ShapeCast2D`, whose box spans
the 4-pixel slots of the grate they walk on. B lays a bomb, which finds the slimes around it with
`bodiesInCircle`; A jumps. `replays/quarry_run.txt` catches a slime, is hurt once, and ends in the water. The
map is made by `python make_quarry_map.py`.

Letters (`letters`, bottom screen) is not in the hub: `run pc letters` or `build START_SCENE=letters
START_SCENE_OTHER=`. It lists the text files in `files/letters/`, which the build packs into the ROM as they are,
and reads them with `rom::read`. Left and Right change the letter, and the bottom line shows its size and
checksum, to compare the PC with the consoles. `replays/letters_read.txt` ends on the lighthouse letter.

Lifts (`lifts`, top screen) is not in the hub: `run pc lifts` or `build START_SCENE=lifts START_SCENE_OTHER=`. Tweens move four
platforms and a press, all `StaticBody2D`s: one goes across, one up and down, one is one-way, and one rocks.
Each platform carries a passenger. A jump from one keeps its speed, and the press crushes the rider, who
starts again. `replays/lifts_ride.txt` rides the first lift and is crushed once.

Crates (`crates`, top screen) is not in the hub: `run pc crates` or `build START_SCENE=crates START_SCENE_OTHER=`.
The porter pushes two crates over a ledge, one of them onto a button, and a stack of three rides a lift.
`replays/crates_push.txt` does it. Blocks (`blocks`, top screen) is a room seen from above with blocks that move by
whole cells (`replays/blocks_push.txt`). The crate and the block are copies of duality's `templates/crates/`.

Hoists (`hoists`, top screen) is the same in 3D, and not in the hub either: `run pc hoists` or `build
START_SCENE=hoists START_SCENE_OTHER=`. One platform goes across, one up and down, one spins, and one rocks,
each with a passenger. `replays/hoists_ride.txt` rides the first and is crushed once by the press.

Harbour (`harbour`, bottom screen) is not in the hub: `run pc harbour` or `build START_SCENE=harbour
START_SCENE_OTHER=`. It joins the title screen and the save slots of the editor's Templates > Menus, and a
slot opens `voyage`, where a boat counts miles and Start opens the pause menu. Quit saves the miles in the
slot. `replays/harbour_buttons.txt` and `replays/harbour_stylus.txt` go through all of it with the buttons
alone and with the stylus alone (but for the Start that pauses).

Pond (`pond`, bottom screen) is not in the hub: `run pc pond` or `build START_SCENE=pond
START_SCENE_OTHER=title` (without the title, the hub's menu above takes the buttons too), with headphones.
A frog on the left and a bell on the right each hold an `AudioStreamPlayer2D`, and the camera follows the
wanderer, so walking moves the sounds between the speakers and fades them. A sends a gust from left to
right (an `AudioStreamPlayer` whose `pan` a tween moves), and Up and Down change the effects' volume.
`replays/pond_walk.txt` walks past the bell, and its sound can be checked frame by frame
(`tools/sound_levels.py`). The bell is made by `python make_sounds.py bell`.

Clash (`clash`, top screen) is not in the hub: `run pc clash`. The hero runs across the large map while
sixteen damage numbers rise around them, past a sign, with a name tag underneath: all `WorldLabel2D`s. The text
in the corner is a `Label` that wraps at its `width`. `replays/clash_run.txt` runs in every direction.

Warren (`warren`, top screen) is not in the hub: `run pc warren` or `build START_SCENE=warren START_SCENE_OTHER=`.
Rooms and tunnels are dug from a seed into an empty map (`TileMapLayer::makeEmptyMap`). A breaks the rock ahead,
B puts rock there, and X digs another warren. Two moles follow the digger with `NavigationAgent2D`s: walled off,
they stop, and they set out again when a way opens. `replays/warren_dig.txt` closes the tunnel to the first room
and opens it again. The tile set is made by `python make_warren_map.py`.

Delve (`delve`, top screen) is not in the hub: `run pc delve` or `build START_SCENE=delve START_SCENE_OTHER=`.
A mine of 160x120 tiles, read from the card in chunks, that the delver digs through: B digs ahead, or up or
down with the d-pad held, and hard rock takes three blows. X saves the tunnels (`MapChanges`), Y goes back to the
last save, and they are there again the next time the game starts. `replays/delve_dig.txt` digs, saves, digs
on, and goes back. The map and its tile set are made by `python make_delve_map.py`.

The backgrounds and the two nine-patch frames are made by `python make_art.py` (no packages), built from small sets of 8x8
cells so each fits a screen's 1023 image tiles; the sprites are drawn in code (`source/look.h`).
The track's shape is in both `make_art.py` and `source/track.h`.

The hub's tune, `sounds/music/hub.ogg`, is made by `python make_sounds.py` (needs ffmpeg): an
original 25-second piece, two bars of intro and an eight-bar loop. Longer than 10 seconds, it is
streamed from the ROM's files rather than held in RAM (docs/learning/streaming.html); its
`hub.import.json` sets the loop point after the intro. It starts in the menu and plays on
through the vignettes.

Build and run like the other examples: `build`, `run` (melonDS), `run pc`.
