# What games still need from the engine (plan, 2026-12-24)

The feature map (site/features.md) covers most genres. This plan holds what a review of it on 2026-12-24
found missing: pausing, sound panning and volumes, moving platforms, pushing, shape queries, maps that
change, label limits, ROM files, DSi cameras, editor conveniences, art loaded per scene, and text beyond
Latin-1. Wireless play stays in docs/console-plan.md (C3).

One piece per session. A session reads *Status*, *Decisions*, its own piece, and the internals pages the
piece names. Each piece is a whole feature (engine, scene file, and editor) with a test for new logic, `///`
docs on everything registered, a showcase scene with a replay, and its DS cost measured in melonDS. At the
end the session updates *Status*, records its decisions on the internals page (site/internals/), adds the
feature to site/features.md, and waits for the owner's approval to commit.

Costs below marked "estimate" come from arithmetic on sizes. Nothing in this plan has been measured yet.

## Status

| Piece | Size | Depends on | State |
|---|---|---|---|
| E1 pausing, hit-stop, and slow motion | medium | | merged 2026-12-24. Tested on the PC and in melonDS, run on a DSi 2026-12-28 |
| E2 sound panning and volumes | medium | | merged 2026-12-24. Tested on the PC and in melonDS, and heard by the owner on a DSi 2026-12-28; open: the owner looks at the Inspector's Sound section and the range circle |
| E3 menu templates: title, pause, options, save slots | medium | E1, E2 | merged 2026-12-24. Tested on the PC and in melonDS (`harbour_buttons.txt`: no dropped frame, slowest 10.1 ms, a scene change); open: the owner adds each view from the editor's Templates > Menus. Harbour run on a DSi 2026-12-28 |
| E4 shape queries, and areas that detect tiles | medium | | merged 2026-12-24. Tested on the PC and measured in melonDS (site/internals/physics.md); open: the owner tries the `quarry` scene and the ShapeCast2D handles in the editor |
| E5a moving platforms, 2D | medium | | merged 2026-12-24. Tested on the PC and in melonDS, run on a DSi 2026-12-28 |
| E5b moving platforms, 3D | medium | E5a | merged 2026-12-27. Tested on the PC and in melonDS; run on a DSi 2026-12-28; open: the owner plays `hoists` |
| E6 pushing | medium | E5a (stacks ride on it) | merged 2026-12-27. Tested on the PC and in melonDS; open: the owner adds a crate from the editor's Templates > Crates. Run on a DSi 2026-12-28 |
| E7a maps that change, in RAM | large | E4 for its tile signals | merged 2026-12-24. Tested on the PC and measured in melonDS (site/internals/rendering-2d.md, "Maps that change"); run on a DSi 2026-12-28; open: the owner plays `warren` |
| E7b streamed maps that change, and saving changes | medium | E7a | merged 2026-12-27. Tested on the PC and measured in melonDS (site/internals/rendering-2d.md, "Maps that change"); run on a DSi 2026-12-28, saving included; open: the owner plays `delve` |
| E8 label wrapping, long text, and text in the world | medium | | merged 2026-12-24. Tested on the PC and in melonDS; open: the owner drags the width handle in the editor |
| E9 a game's own files in the ROM | small | | merged 2026-12-24. Tested on the PC and in melonDS, where a 300 KB file read the same bytes; the same bytes on a DSi from its SD card 2026-12-28; open: a file dropped on `files/` in the editor |
| E10 DSi cameras | large | | E10a: the probe (`hardware_probes/camera/`) ran on a DSi 2026-12-28, numbers below. Decisions 8 and 9 made. E10b: the Camera layer, the DSi driver and `camera::` work on a DSi (`examples/camera`, 2026-12-28); the pictures' memory comes with a Camera layer in a screen plan; the editor's canvas gets a test card (not looked at yet); left: a showcase scene, a webcam on the PC |
| E11 editor conveniences | five small pieces | | merged 2026-12-27. Tested on the PC, and a restart checked on the PC host with showcase; open: the owner tries all five in the editor |
| E12 art loaded per scene | large | | shelved 2026-12-28 after E12a: no game is near the limit (decision 10) |
| E13 text beyond Latin-1 | large | E8 | not started |

The table is in the suggested order. E1 comes first because the templates, and every later node that
moves by itself, must follow its rules.

## Decisions for the owner

Each has a recommendation. A piece starts once its decisions are made.

1. E1: what a pause covers. Decided 2026-12-24 as recommended: both screens at once, `stage.setPaused(true)`, because a pause
   menu often opens on the other screen. Per-screen pausing would need a rule for signals and references
   that cross screens.
2. E1: the lid's callbacks are named `onPaused()` and `onResumed()`, which would now read as the pause
   menu's. Decided 2026-12-24 as recommended, with `input::lidJustClosed()` kept beside them: rename them to `onLidClosed()` and `onLidOpened()` before more games use them. The
   cost is an edit in the examples, the course, and any game that stores on the lid.
3. E1: slow motion. Decided 2026-12-24 as recommended: pausable nodes run on one frame in N. Scaling time instead would need
   every script to multiply its velocities by the scale, since scripts count in pixels per frame.
4. E5: whether a body moved by a tween or a path carries its riders without being told to. Decided 2026-12-24
   as recommended: yes, for every `StaticBody` that moved this frame, with no new node type. Godot has a
   separate `AnimatableBody2D`. Decided with it: such a body also pushes characters in its way (doors,
   presses), a jump keeps the platform's speed by default, and E5 is split into 2D (E5a) and 3D (E5b).
5. E6: pushing as a new node, `PushableBody2D`, or as a setting on `CharacterBody2D`. Recommended: the new
   node, so a crate carries its own weight and friction, and a character states only how hard it pushes.
   Decided 2026-12-27, against that recommendation: no new node. `weight` and `pushStrength` are properties of
   `CharacterBody2D`, and a crate is a template with its gravity and friction in a script
   (site/internals/physics.md, "Decisions").
6. E6: whether 3D gets pushing now. Decided 2026-12-27 as recommended: no. Only spheres and capsules move in 3D today, so a
   crate first needs moving boxes, which is its own piece of physics work.
7. E8: text in the world as hardware sprites or on the text layer. Decided 2026-12-24: sprites. A sprite moves for
   free once its text is drawn, while the text layer redraws a label whenever it crosses pixels within a
   cell. The cost is sprite memory and some of the 128 sprites.
8. E10, decided 2026-12-28 as recommended: what the first version of the cameras is for. A live picture on a screen, a photo the
   game keeps or saves to the SD card, and the pixels open to the script. Face tracking and codes (QR) wait
   for a game that needs them.
9. E10, decided 2026-12-28 as recommended: what a DS game does with a camera node. `camera::available()` is false and the node
   shows nothing, so one ROM can run on both consoles.
10. E12: which assets leave RAM first. Decided 2026-12-28 on E12a's numbers: none until a game runs short of RAM,
    and then the 3D textures first.
11. E13: which languages. Recommended: Japanese, Cyrillic, and Greek. Right-to-left scripts and scripts
    whose letters change shape (Arabic, Hindi) stay out.
12. E11c: several nodes in the 3D view. Decided 2026-12-24 as recommended: a move shifts them together, and
    each turns or scales about its own origin. Arrow keys nudge along the two ground axes closest to the
    view by 0.1 m, or by the snap step with Shift; Page Up and Page Down nudge up and down.
13. E11d: materials. Decided 2026-12-24 as recommended: edited in the Inspector when the file is selected in
    FileSystem, with the 3D view following. Mesh layer names are a `meshLayers` list in `project.json`,
    apart from the collision layers'.
14. E11e: restarting the running game when a script is saved. Decided 2026-12-24 as recommended: a "Restart on
    save" switch in the Play options, off by default. The game returns to its scene with fresh state.
    The time from save to running is measured first.
15. E7, decided 2026-12-24 as recommended:
    - The mark is `changeableCells`, since `editable` already means something else in scene files.
    - `makeEmptyMap(columns, rows)` keeps the tile set of the layer's map, so no new property type is needed.
    - On a streamed map whose table of changes is full, `setCell` returns false and logs it, because a player
      who keeps digging reaches the limit in normal play. The default is 1024 cells (E7b).
    - Saving is a `DL_SAVE` member, `MapChanges<256>`, 4 bytes a cell, for maps of up to 65,536 cells. A
      generated level saves its seed (E7b).
    - Agents plan again when a wall crosses their path, or when a wall opens and they had no path.

## E1 Pausing, hit-stop, and slow motion

A game has no way to stop its world while a menu stays alive, so each script has to test a flag.

- `Node::processMode`, with Godot's names: `Inherit`, `Pausable`, `WhenPaused`, `Always`, and `Disabled`. The
  root's `Inherit` means `Pausable`. It is a registered property, so the Inspector shows it on every node.
- A paused node skips `engineProcess()` and `process()`. That covers animated sprites, Timers, particles,
  scrolling, and navigation agents, but each engine pass outside `process()` needs its own check:
  - Tweens and coroutines wait with their owner. Both already know which node owns them. One owned by the
    tree counts as `Pausable`.
  - GUI input reaches only controls that run, and focus moves into a `WhenPaused` menu when it opens.
  - Overlap signals are held. Areas compare again on the first frame after the pause.
- Music plays on. A game lowers it with E2's volume.
- `stage.freezeFor(frames)` is a hit-stop: a pause that ends by itself and leaves the pause flag alone.
  `stage.setSlowMotion(n)` runs pausable nodes on one frame in `n`.
- Idle frames (site/internals/frame.md): a paused scene counts as calm, so a pause menu saves battery.
- Wireless play runs in lockstep, so a pause must come from shared input. Note this in the reference.
- Editor: `processMode` in the Inspector, and a pause mark in the scene tree for nodes that differ from their
  parent.
- Check: a showcase scene with a walker, a tween, a Timer, particles, a coroutine, and a menu. A replay
  pauses it for 60 frames and the printed state matches an unpaused run shifted by 60.
- Cost, melonDS, the platformer's `crowd` replay (84 nodes): process 619 -> 667 µs a frame, 0.6 µs a node;
  busy time unchanged (273 -> 275 ms a second). A `Node` is still 40 bytes.

## E2 Sound panning and volumes

The DS has two speakers, and each of its 16 channels has its own volume and pan. The engine sets every
effect to the centre today (`duality/platform/nds/audio.cpp`). Streamed music is already stereo, and tracker
modules pan their own notes. The speakers sit close together, so panning is clearest on headphones.

- `audio::play(name, volume, pitch, pan)` and `AudioStreamPlayer::pan`, from -1 (left) to 1 (right).
  `volume` and `pan` follow a tween while the effect plays: Maxmod can change both on a playing sound.
  Chip sounds set their own channel's pan. Music ignores `pan`.
- `AudioStreamPlayer2D`: pan from the node's place on the screen, volume from its distance to the middle
  of the view, with `maxDistance`. It reads the camera of the screen it is on. A 3D version uses `Camera3D`'s right axis.
- `audio::setMusicVolume` and `audio::setEffectsVolume`, for an options menu. They multiply each sound's own
  volume and the fades, and jingles follow the music's. The names say what they set, and named mixing
  buses are left out because the hardware has no bus to put effects on.
- An effect recorded in stereo is still averaged to mono, since stereo would take two channels.
- Editor: a pan field with a play button in the Inspector, and the 2D node's range as a circle.
- Check: the PC host's sound output has the expected left and right levels, tested without a device. The
  owner listens once on the DSi with headphones.

## E3 Menu templates

Four views for the editor's Templates menu, in a new folder `templates/menus/`, built from existing
controls like the dialogue and item views.

- Title screen: start, continue (only with a save), options.
- Pause menu: resume, options, quit to title. It opens on an action and uses E1.
- Options: music and effects volumes, language (when the game has a `strings.csv`), and text speed. It
  keeps them in its own save slot, `"settings"`, so erasing a game leaves them.
- Save slots: three slots with a line of the game's choosing, and copy and erase with a question first.
- Check: each view is added to an empty project through the editor and works with the buttons alone and with
  the stylus alone.
- Built 2026-12-24 (site/internals/gui-and-input.md, "Menu views"; site/guides/menus.md). `save::exists` and
  `save::copy` joined the engine for it. The title screen and the pause menu bring the options menu along.
  The options hold the text speed, but the dialogue and message views don't read it yet: a game sets
  `revealSpeed` from `gameOptions`.

## E4 Shape queries, and areas that detect tiles

Scripts can cast a ray. The physics server also moves a shape along a line (`castShape`), but that call
takes the server's own types and appears in no example or guide.

- 2D: `physics().bodiesInCircle(centre, radius, mask, out, capacity)`, `bodiesInBox(...)`, and
  `bodiesAtPoint(...)` fill an array and return the count, as `nodesInGroup` does. Each has a form for areas.
- 3D: `bodiesInSphere(...)`, with the same shape.
- `ShapeCast2D`, beside `RayCast2D`: a shape swept along a line, for a wide beam or a ledge check.
- Queries see positions as of the last physics pass, and the reference must say so.
- Areas and tiles: a tile shape with the Tiled property `area` blocks nothing and is seen by areas (spikes,
  water, ladders). `Area2D` gains the signals `tilesEntered(layer)` and `tilesExited(layer)`, once for the
  first and the last such tile, and `tilesTouched(layer, out, capacity)` for the cells (built with the layer
  as an argument, since a cell means nothing without its layer). One signal per cell was
  rejected because a wide area over water would send dozens a frame.
- Update the notes in `duality/nodes/2d/physics/area2d.h`, which say areas don't detect tiles and still name
  a Makefile flag for the pair limit.
- Check: a platformer scene with spikes painted in Tiled, and an explosion that finds the enemies in a
  circle. Measure 8 areas over a full screen of tiles.

## E5 Moving platforms

A `CharacterBody2D` standing on a body that moves is left behind, or falls through the snap distance.

- The engine keeps how far each `StaticBody2D` moved and turned in the last frame, from its global
  transforms, so a tween, a path, a keyframe animation, or a script can all move it.
- E5a moves riders in a pass of its own after propagation (site/internals/physics.md, "Moving platforms"),
  since tweens run after `process()` and a rider moved inside `moveAndSlide()` would be drawn one frame
  behind.
- `platformVelocity()` lets a script keep the platform's speed in a jump, and `platformOnLeave` does it
  automatically (add, add upward only, or nothing).
- `crushed()` is true when the platform pushed the body into something solid. The game decides what happens.
- One-way platforms work the same way. The 3D body gets the same rules in E5b, through its own
  push-out (`character_body3d.cpp`).
- Check: platformer scenes with a horizontal lift, a vertical lift, a turning bar, and a one-way lift.
  Tests cover riding for 600 frames without drift.

## E6 Pushing

Bodies stop at each other today, and a rigid-body solver stays out (site/internals/physics.md).

- Built differently: decision 5 replaced the node with two properties and a template, `gridStep` became the
  template's grid block, and `bounce` was left out.
- `PushableBody2D`: a body with `weight`, `friction`, `gravity`, and `bounce`. It falls, slides to a stop, and
  is moved by what pushes it.
- `CharacterBody2D::pushStrength`, 0 by default. A body that runs into a crate gives it the motion that
  strength against weight allows, and moves only as far as the crate really went.
- A crate can push the next one, up to 4 in a row. Crates stand on each other through E5. They never tip or
  turn.
- A `gridStep` setting moves a crate by whole cells, for block puzzles.
- Check: a crate pushed onto a button, over a ledge, against a wall, and a stack of three on a lift.
  Measure 16 crates.

## E7 Maps that change while the game runs

`TileMapLayer` can read its cells but not change them, which rules out digging, farming, breakable blocks,
puzzle boards, and generated dungeons.

- `setCell(cell, tile, flipX, flipY)`, `eraseCell(cell)`, and `fillCells(topLeft, columns, rows, tile)`. Any tile of the layer's
  tile set can be placed, since the converter keeps the whole set.
- E7a, maps in RAM: a layer marked `changeableCells` copies its cells into scene memory when it enters the tree, 2
  bytes a cell. A 64x64 map takes 8 KB of the default 64 KB. Without the mark, `setCell` stops with a
  message that names it.
- E7a, an empty map made in code: a size and a tile set, for a generated level.
- E7b, streamed maps: a table of changed cells, laid over each chunk as it loads. Its size is an engine limit,
  and a full table refuses the change (decision 15).
- A change in view writes that cell into the window instead of rebuilding it (a rebuild is about
  2.3 ms).
- Collision reads the same cells and follows at once. The 2D navigation region updates the cell's bit, and
  agents whose path crosses it plan again.
- E7b, saving: `forEachChangedCell` and a compact form for `DL_SAVE`, which needs care with the 4 KB save limit.
- Choosing edge tiles automatically (Tiled's terrains, at run time) is left for a later piece.
- Check: a generated dungeon (E7a, the `warren` scene) and a digging game on a streamed map (E7b, the `delve` scene).

## E8 Label wrapping, long text, and text in the world

A `Label` is one line of 47 characters, and longer text is cut without a word.

- E8a: `Label::width`, 0 by default. With a width the text wraps, by the code `RichTextLabel` uses. A Label
  has no reveal, so its line breaks need not be kept, and its size in RAM stays near today's. The
  reveal and markup stay in `RichTextLabel`, as decided earlier (site/internals/text-and-dialogue.md).
- E8a: text from the scene file is pointed at, not copied, so its length has no limit. Check first that the
  PC host's live reload keeps that text alive. Only text set from code keeps the limit.
- E8a: cut text is reported. Debug builds log the label's name and the limit's name, once per label.
- E8b: `WorldLabel2D`, text that scrolls with the camera, for damage numbers, name tags, and signs. Its text
  is drawn into sprite memory once, then moves as sprites and sorts by `zIndex`. Up to 64x32 pixels fits one
  sprite, 1 KB at 16 colours. `ScreenAnchor2D` remains the way to hold a speech bubble over a character.
- Editor: wrapping shown on the canvas with a handle for the width, and a warning on text that code-set
  limits would cut.
- Check: 16 damage numbers rising over a scrolling map, measured against the same with Labels. Done with the
  showcase's `clash` scene: 0.26 ms a frame less than Labels (site/internals/text-and-dialogue.md).
- Left out: the warning on text that code-set limits would cut. Text in a scene is never cut now, so the
  warning would mark every wrapped paragraph; the log says when a script's text is cut.

## E9 A game's own files in the ROM

The engine reads files packed into the ROM (`platform::openRomFile`), and a game can't.

- A project folder `files/` is packed as it is. Names keep their case, and the PC host reads the folder.
- `rom::read(path, offset, out, capacity)`, `rom::size(path)`, and `rom::listFolder(path, each)`, which mirror
  `card::`. Like `card::`, each call blocks. A missing file returns -1.
- A form that spreads a long read over frames joins later if a game needs it.
- Not for tables or text, which have their own checked routes (site/guides/game-data.md).
- Check: the same file reads the same bytes on the PC, in melonDS, and on the DSi from the SD card.

## E10 DSi cameras

The DSi has a camera inside, facing the player, and one outside. libnds drives both: the ARM7 sets them up
over I2C, and a DSi-only DMA channel copies each picture into RAM. The hardware converts to the DS's 15-bit
colours. The PC's SDL3 can open a webcam. melonDS can feed its emulated DSi cameras a still picture, but its DSi
mode needs the BIOS and NAND dumped from a DSi, and our copy has neither (2026-12-24).

A live picture is 256x192 at 2 bytes a pixel, 96 KB a frame. A photo is 640x480, 600 KB, which is why this
fits only the DSi's 16 MB.

- E10a, the probe (`hardware_probes/camera/`): it answers what the headers can't, and reports to the PC by
  itself.
  - Pictures a second, live, from each camera, and the time to switch between them.
  - What the copy and the upload to VRAM cost the ARM9, and whether live pictures tear.
  - Whether the cameras work in our own ARM7 program, whose power button code shares the I2C bus, and
    alongside the debug link's Wi-Fi. The camera's message channel must be installed there.
  - How a photo is taken and how long it takes.

  Measured on a DSi, 2026-12-28, in a dim room, no DMA errors:
  - Both cameras work in our ARM7 program, with Wi-Fi joined, and the power button arrives while one is live.
  - A picture every 117.7 ms (8.5 a second). An earlier run had some 98 ms apart; the rate may depend on the
    light, which is not tested.
  - `cameraInit` 0.25 s, 0.45 s with Wi-Fi. A change of camera takes 0.15 s to the first picture, and the
    first picture is black in the tests: show from the second, about 0.27 s.
  - The DMA can write straight into VRAM at the same rate, two banks swapped in the VBlank; the owner saw
    nothing wrong in the live picture. Copying from RAM instead costs 1.5 ms by DMA, 3.1 ms by memcpy.
  - Pictures arriving slow the ARM9's memory reads by under 1 %.
  - Photo: 0.12 to 0.13 s to enter capture mode, then about 0.15 s to the first picture. RGB works at
    640x480, so the 150 ms conversion from YUV isn't needed. Back to a live picture: about 0.28 s.
  - 600 KB to the SD card: 0.1 s.
- E10b, the engine. Built so far (2026-12-28), with what differs from the list below:
  - The picture goes through RAM and is copied in VBlank (site/internals/rendering-2d.md): one VRAM bank instead
    of two, for 1.5 ms per picture. The screen plan role is `Camera`, on the main engine only.
  - Opening a camera is spread over frames; the first picture comes after 0.6 to 0.8 s, after a change 0.27 s.
  - After a change of camera the port often reports an error and stops. The driver starts the picture again,
    which adds up to 0.17 s; why it happens is not known.
  - The rate stayed at 8.5 pictures a second at every brightness tried.
  - The camera closes when no `Background2D` shows it any more, not when the scene leaves.
  - No switch in `project.json`: a Camera layer in the project's or any scene's screen plan makes the build
    reserve the pictures' 192 KB at the start (`dlUsesCameras` in scenes.cpp), on a DSi only. A switch would
    only repeat the plan, and could be forgotten.
  - A scene file names the picture as the texture `camera/live`; a script only calls `camera::open()`.

  The list it started from:
  - `camera::available()`, `camera::open(Inner / Outer)`, `camera::close()`, and `camera::takePhoto(into)`.
  - `CameraTexture`, which a `Background2D` shows. It needs a new screen plan role for a picture with a
    colour per pixel. A 256x256 one fills a 128 KB bank by itself, so the plan must say what it displaces.
  - The last picture's pixels, for scripts that look for colour or movement.
  - The buffers are reserved only in games that turn cameras on in `project.json`, which also makes the game
    a DSi one or sets `available()` false on a DS.
  - The camera closes when the lid shuts or the scene leaves, and opens again after.
- E10c, photos: save to the SD card as a file a PC opens, and load one back as a picture. Choose the format
  by its cost on the DS (BMP needs no encoder, JPEG is far smaller).
- E10d, an AR demo without markers (agreed with the owner 2026-12-28): catch ghosts that float around the
  player. The shift between one live picture and the next turns the `Camera3D`, and the 3D engine draws the
  ghosts over the picture. It follows turning, not walking, and drifts, so ghosts wander and reappear. First
  step: record live pictures on a DSi while turning, and try the tracking on the PC with them, to see whether
  8.5 pictures a second is enough. Later, maybe: an object on a textured surface the player taps.
  - Recorded 2026-12-28 with `hardware_probes/camera_turn/`: 213 pictures of 128x96 in 25 s, one dim room. The
    shift was found at 64x48, by a careful search (correlation over every shift) and by a cheap one (column
    and row brightness sums, looked for near the last shift). Error against a direct comparison of the two end
    pictures, while the camera moved, in pixels of the 256-pixel screen: careful 2 after 0.5 s and 3 after 0.9 s
    (90%: 6 and 17), cheap 4 and 7 (90%: 9 and 24). Standing still it doesn't drift.
  - 11% of the steps can't be told: a blank wall (2.5 s of the turn) and blur in quick turns. Drift over a full
    circle could not be measured. So a ghost holds its place for seconds, not for a turn: it bobs by itself,
    keeps its last motion and fades when tracking is lost, and reappears near the view.
  - One ghost over the live picture (`examples/ghost`, on a DSi 2026-12-28): the cheap search takes 2.9 ms a
    picture, 3.2 at most, and 11% of 1,280 pictures were lost. The owner: mostly fine; it drifts after moving
    too fast, as expected.
  - The view where the ghost took its place, remembered as 32x24 cells and searched for in later pictures
    (`remembered_view.h`), corrects the drift when the player looks there again. On the recording: 49 of 63
    returned-to views known, 1.2 pixels off, and none of 833 other views taken for it. The column and row sums
    alone knew 1 in 6. On a DSi the search takes 3 ms a frame over 25 frames. The owner: works.
  - Sending the recording by debug::log crashed twice in dswifi's lwIP, cause not known (the probe's README): a
    debug build that logs a lot may crash on a DSi.
- PC host: a webcam, or a picture or folder given with `--camera PATH`. Replays use the pictures, so tests
  repeat exactly.
- Editor: the picture's place on the canvas shows a test card, and Project Settings holds the switch.
- Showcase: a photo booth with a frame drawn over the live picture, and a game that reads a colour.
- Check: the PC host with a still picture, then a DSi. melonDS can stand in for the DSi, except for speed,
  only once it has a DSi's BIOS and NAND.

## E11 Editor conveniences

Five small pieces, each its own commit. Known limitations are in docs/editor-plan.md, section 12.

- E11a, a Problems panel: errors from the compiler and the converters as a list. A click opens the file at
  the line, or selects the node in its scene. (The panel existed when this plan was written; only the
  node's selection was missing.)
- E11b, `NodeRef` values that follow a renamed or moved node, in one undo step. Connections do already.
- E11c, the 3D view: handles move every selected node, arrow keys nudge, and a box selects.
- E11d, a material inspector: edit `materials/*.material.json` with the 3D view as preview, and name the mesh
  layers.
- E11e, code changes without losing your place: after a rebuild the PC game starts again in the same scene.
  Measure the time from save to running first. Swapping code inside the running game (docs/roadmap.md) is
  worth its own design only if the build itself turns out to be the short part.
  Measured 2026-12-24 on showcase, with other builds running on the PC: `build registry` then `build pc`
  took 27.5 s, both in one make 14.2 s, and the restarted game reported its scene 0.3 s later. A build with
  nothing to do takes about 13 s, nearly all of it make reading `duality.mk` and the dependency files, so
  that is what to shorten next; swapping code in the running game would not avoid it.

## E12 Art loaded per scene

Textures, models, and sound effects are compiled into the program, so a DS game's art and code share 4 MB
for the whole run (site/internals/assets-and-memory.md). This is the largest piece and needs a design session.

- E12a, measure: for the largest games we have, how many bytes are textures, models, animations, and
  effects, and how much each scene uses. Read speeds from the ROM file system on the DSi and in melonDS.
  Measured 2026-12-28 from the linker's map files, in KB of the DS's 4096. Heap use at run time is not included, and
  neither are the read speeds, which matter only if this piece goes on:

  | Game | Textures | Models, animations | Sounds | Code and other data | Zeroed blocks | Total |
  |---|---|---|---|---|---|---|
  | wizard (3D, two levels) | 0 | 585 | 111 | 804 | 696 | 2196 (54%) |
  | showcase (42 scene files) | 75 | 0 | 48 | 1276 | 826 | 2225 (54%) |
  | launcher | 397 | 0 | 65 | 824 | 852 | 2137 (52%) |
  | lantern_courtyard (3D) | 19 | 300 | 166 | 739 | 680 | 1904 (46%) |
  | falling_catch (2D) | 106 | 0 | 132 | 793 | 699 | 1729 (42%) |

  - A baked 3D level costs about 250 KB. 200 KB of it is the ground's and the sky's Compressed4x4 textures, which only
    go to video memory. The wizard has about 1.8 MB left, room for about seven more such levels.
  - 2D art is small: the platformer's map takes 8 KB, and all of falling_catch's pictures take 106 KB.
  - The engine's own zeroed blocks, about 690 KB, are larger than any game's art. Two were reserved in games that had
    no use for them: 128 KB for the pixels of imported bitmaps and 64 KB for the pieces of large maps. Since 2026-12-28
    the generated code brings them only where they are needed (site/internals/assets-and-memory.md), and the wizard takes
    190 KB less than in the table.
- E12b, design with the owner. The questions:
  - Who lists a scene's assets. The scene run already adds up a scene's textures and polygons, so the
    build could write the list, plus names that scripts load in code.
  - Where loaded assets live. The simplest is one block, emptied at a scene change, beside a set that stays
    for the whole run. Sharing between two scenes in a row then means loading twice.
  - What happens to art that VRAM holds whole. Its RAM copy could go after the upload, but sprites that
    change frames may read from it.
  - How a load shows. A transition covers it, and a long one needs a loading scene.
  - Two screens change scenes separately, so the block may need two ends, as scene memory has.
- E12c onward: textures, then models, then effects (Maxmod can load and unload single effects). Small games
  keep everything compiled in, chosen in `project.json`.

## E13 Text beyond Latin-1

Fonts hold 224 characters, one byte each, so a game can't be translated into Japanese or Russian.

- Text becomes UTF-8 from the source files to the screen, and the markup codes are encoded so that they
  can't be mistaken for a character. Fonts look a character up in a sorted table.
- The build collects the characters that scenes, `strings.csv`, and stories use, and packs only those. A font
  file can add ranges for text that arrives at run time (names, a launcher's titles).
- Lines may break between Japanese characters, except before closing marks and after opening ones.
- The on-screen `Keyboard` gets a page per language. Kana input without kanji is enough at first.
- E13b, for the launcher: a full font on the card, with characters read when first needed.
- Check: one showcase scene in English, Japanese, and Russian, and the cost of drawing a full text box
  compared with today.

## Smaller gaps, kept so they aren't lost

- `Label` colours: 15 pairs a screen. No plan until a game meets the limit.
- Four image layers a screen, 16-colour tiles, and large bitmaps: docs/2d-todo.md.
- The conversion of hand-wrapped scene files on first save, and the colour picker's undo steps:
  docs/editor-plan.md, section 12.

## Left out on purpose

- A rigid-body solver, as decided in site/internals/physics.md.
- Video playback. Streamed pictures would need a format and a decoder, and no game has asked.
- Internet play, which waits for local play and for a game (docs/console-plan.md, C3b).
