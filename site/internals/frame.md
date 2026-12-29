# The frame

The engine runs one fixed step per display frame. The DS draws 263 lines a frame at 59.83 Hz, so a
frame lasts 16.7 ms. Lines 0 to 191 are visible. During the last 71 lines, the vertical blank
(VBlank, about 4.5 ms), the screens draw nothing and the hardware's registers and video memory
(VRAM) can change without tearing the picture. `app::loop()` in `duality/app.cpp` is the whole
frame, and the order below is the order in that function.

## Order of the passes

1. Input. `platform::pollInput` reads the buttons, the stylus, the lid and the microphone level,
   and a replay script, if one plays, overwrites that reading. `input::update` turns it into the
   frame's snapshot, which every node reads for the rest of the frame. A language change asked for
   in the last frame takes effect here, and a lid that opened or closed calls `onLidClosed()` or
   `onLidOpened()` on every node.
2. The GUI pass. Focus moves, taps land, and `ui_accept` presses a button. A button's `pressed`
   signal therefore fires before any `process()` of the same frame.
3. `process()` on every node, parents first. The two trees run one after the other, each with its
   input muted while its scene's transition runs.
4. Tweens and coroutines. Tweens step after `process()`, so a value a script set this frame and a
   tween's value both reach the picture of this frame. Coroutines resume the frame waits that are
   due.
5. Transitions. A fade or slide advances one step, and once its "out" half covers the screen, the
   scene change it waits for is booked for the end of the frame.
6. Propagation. Each `Node2D`'s global transform and visibility is computed from its parents. Static
   bodies that moved then carry and push characters ([physics](physics.md#moving-platforms)), and the
   cameras follow their targets.
7. The overlap pass. Areas and bodies that started or stopped overlapping send `areaEntered` and
   `areaExited`. Then each `VisibleOnScreenNotifier2D` whose box came into view or left it sends
   `screenEntered` or `screenExited`.
8. Frees. The nodes queued with `queueFree()` leave the tree, and their pool slots are freed.
9. Audio. Music fades step.
10. Rendering. The renderer walks both trees and writes a `DisplayState`, a plain description of
    what both screens show (sprites, maps, palettes, line tables, and the 3D state). Nothing touches
    the hardware in this step.
11. `platform::present()` hands the `DisplayState` to the hardware (next section).
12. Scene changes, moves and swaps that code asked for during the frame are applied.

If the lid closed during the frame, the console sleeps after step 12. Every node has had
`onLidClosed()` and one frame to act on it, so a save in progress is never cut in half.

## The DSi's power button

A press of the DSi's power button gives the game a last chance to save. The DS has a power switch
that cuts power at once, so this is DSi only: builds with duality's own ARM7 program, `DSI_SYSTEM :=
1`, which `CONSOLE := DSi` sets. A `CONSOLE := DS` ROM without it runs BlocksDS' prebuilt ARM7 on a
DSi, which resets at once.

The power chip raises an I2C interrupt on the ARM7, and its register 0x10 says which press: 0x08
when the button goes down, then 0x01 on release after a tap or 0x02 once it is held. libnds' handler
resets or powers off at once. Duality's ARM7 (`duality/platform/nds/arm7/`) puts its own handler in
place of that one, sends the ARM9 one message and waits. The press then takes the lid's path:
`RawInput::powerPressed`, `onPowerButton()` on every node in step 1 (muting doesn't hide it, and it
wakes an idle frame), then, after step 12, `platform::powerButtonHandled()` answers the ARM7. A tap
then ends the ARM7's main loop, which returns to the loader (TWiLight Menu++, dlreceive) or restarts;
a held press powers off. If no answer comes within 3 s (a stuck ARM9), the ARM7 acts anyway. The
PC host's F8 presses the button; after the frame the host quits.

Measured on a DSi (2026-12-22, `hardware_probes/power_button/`): after a tap the chip waits for the
ARM7 (still on 28 s later); after 0x02 it cuts the power 3.3 s later whatever the ARM7 does. A 4 KB
save takes 15-23 ms.

The handler goes in only when the ARM9 asks: a release build on its first frame, a debug build once
its link has joined Wi-Fi. Installed at start-up, it kept Wi-Fi from ever joining on the DSi (three
runs; the same build without it joined in 9 s). Why is not known: the handler only reads the register
libnds' own one reads. In a debug build a press before Wi-Fi has joined resets at once.

A pass that reads global transforms goes after step 6. Inside `process()`, a node's global
transform is the one from the last frame.

## Changing the tree during a pass

`process()` first copies a list of every node, in pre-order, into frame memory and then walks that
list. A node added during the pass starts in the next frame, and a node removed during the pass is
skipped. `addChild` and `removeChild` are therefore safe anywhere in game code. Frame memory is reset
at every such walk, so nothing may keep a pointer into it from one pass to the next.

Freeing a node, changing a scene, changing the screen plan, and moving or swapping scenes between
screens all wait for the end of the frame (or for a transition's "out" half). The code that asks for
one only records the request and continues safely in the current frame.

## Present and VBlank

The hardware draws frame N while the CPU computes frame N + 1. `present()` on the DS follows the
order below, and the comments above each block of `platform/nds/platform.cpp` explain the details.

1. Copies of state that lives in main RAM are written, and changed background maps are prepared.
2. The line tables are staged into the set that the direct memory access (DMA) channels are not
   reading. A line table holds one value per screen line, such as a scroll offset or a window edge,
   and an HBlank DMA copies the next entry into its register after each line is drawn.
3. The 3D command list is sent to the geometry engine by DMA. The send runs while the CPU waits for
   VBlank, so it costs the CPU nothing.
4. The CPU waits for VBlank. The VBlank interrupt arms the line DMAs from the tables `present()`
   handed over last, and it does so every frame, including a frame the main loop misses.
5. In VBlank, the CPU writes the registers first and then copies the object attribute memory (OAM,
   the sprite list), the palettes and the tiles, which can take most of VBlank.

Video memory the shown frame uses is never rewritten or reused before the next `present()`. A freed
run of VRAM stays taken until then (`platform/frame_safe_allocator.h`), and a rewrite of a run on
screen waits in a queue with a byte budget per VBlank (`platform/vram_write_queue.h`). A rewrite
that does not fit the budget waits for the next VBlank.

The PC host follows the same order. Its `present()` models the DS's display in software
(`platform/pc/ds_display/`) and then waits on a high-resolution clock until 1/59.83 s has passed
since the last frame.

## Overruns and frame times

A frame whose work does not end before VBlank misses it. `present()` then waits for the next one,
so the screen shows the old picture twice and the game runs at half speed for that frame. The
engine never skips game time to catch up.

`FrameWatch` (`duality/frame_watch.h`) counts the VBlanks between presents. Two or more mean a frame
was dropped. Every second with a drop writes one line to the log with the slowest frame and its
stage times, and `app::showFrameTimes(true)` shows the second's averages on the debug text layer.
The PC host presents once per frame by construction and never drops one, so frame times only mean
something on the DS or in melonDS. A replay build (`build REPLAY=SCRIPT`) plays a script on the DS
and shows the worst second's times at the end. Below them the overlay shows the slowest single frame
since the start, with its frame number and its two longest stages: a scene change's one-off hitch
lands there even when the second around it averages out well.

## Games on several consoles

While a `LocalSession` is in use (`duality/nodes/lockstep/local_play.h`), the loop has a few more
steps. After `pollInput` it reads the packets that came. In a game, if another console's input for
this frame is still missing, the frame doesn't run: the picture stays, the packets go out again and
the loop tries at the next VBlank. `input::update` waits with it, so a button pressed meanwhile is
still seen as pressed. When the inputs are complete, they become `input::player(n)`'s, this console's
own input goes out, and the frame runs as any other. Sending before the frame rather than after it
matters: each console's input reaches the others a frame sooner, and the input delay has to cover the
whole trip. After the frame, on every 16th one, a checksum of both screens' trees goes to the host,
which stops every console if one differs.

When the host starts the game, every console empties both screens and loads the scene at the end of
the frame, with `Random::game()` seeded alike just before, and any pause, hit-stop or slow motion ended. During the game the lid is ignored and
every frame runs, idle frames or not, because the consoles must run the same frames.

## Idle frames

A game can turn on idle frames with project.json's `lowProcessorMode`, or at run time with
`SceneTree::setLowProcessorMode` (`duality/nodes/tree/idle_frames.h`). The loop then still wakes at
every VBlank and reads the input, but it skips the frame unless something asked for it. An idle
frame runs only `audio::update()`, because the streamed song's reads from the cartridge happen
there, and then `platform::presentIdle()`, which waits for VBlank and copies nothing. The 2D engines
redraw from VRAM at every refresh, so the picture stays. The 3D engine draws its last list again
when no new one is swapped in: in melonDS, a still 3D scene with 58 of every 60 frames idle kept its
whole picture (2026-12-22; not yet checked on a DSi).

A frame runs when there is input: a button or the stylus held or just let go, the lid moved, the
DSi's power button pressed, or the microphone in use. It also runs when a part asked for it. A Timer asks for the frame of its timeout,
an animated sprite for its next picture, a coroutine for the frame it waits for, and a sound effect
for its end. Tweens, transitions, particles, wave effects, walking agents, path searches and
revealing text ask for every frame while they run. A script that changes things every frame on its
own calls `requestFrame()`.

Frame counts include idle frames. `idle_frames::step()` says how many frames a run frame stands for,
and the counting parts advance by it, so a Timer fires on the same frame with the mode on or off.
Display capture at every frame (dual-screen 3D, SubViewports, multipass) keeps every frame running,
because the captures alternate between pictures (`platform::needsEveryFrame`). `FrameWatch` counts
an idle frame's VBlank as shown, not dropped, and the PC monitor's Time tab shows the idle frames of
the last second.

The frame-time overlay (`app::showFrameTimes`) shows `busy`, the loop's CPU time per second with
idle frames included, and `idle`, the idle frames of that second. On the launcher's home screen in
melonDS (2026-12-22), busy time fell from 257 ms a second to 76 ms with idle frames on: 45 of 60
frames were idle, with the fox's animation and the follow-up frames running the rest. This counts the
loop's stages, not `present()`'s copies in VBlank, which idle frames also skip.

## Pausing

`pausing::beginFrame()` (`duality/nodes/tree/pausing.h`) decides once per VBlank which nodes run. Each
node has a `processMode`, and `Inherit`, the default, takes the parent's. The mode in force is one of
four:

| Mode | Runs |
|---|---|
| `Pausable` (a root's default) | unless the game is paused, in a hit-stop, or on a frame slow motion skips |
| `WhenPaused` | only while the game is paused |
| `Always` | every frame |
| `Disabled` | never |

`SceneStage::setPaused`, `freezeFor` and `setSlowMotion` are the three requests. One state serves both
screens, because tweens and coroutines come from pools that the two trees share. A request takes effect
at the next frame, so every node in a frame gets the same answer whatever its place in the tree.

`SceneTree` leaves the nodes that don't run out of the list `process()` walks. The parts outside
`process()` ask `pausing::runs()` themselves. A tween and a coroutine wait with the node that owns them,
and a coroutine's due frame moves back by the frames it was held. A `Camera2D` stops smoothing. An
overlap pair whose detector doesn't run keeps its old state, so an area compares again on its first
frame after the pause. Signals are plain calls and still reach a paused node. The lid, power button and
language calls reach every node.

A button's `pressed` lasts one frame, and a held node would miss it. `input::updateHeldOver()` keeps a
second input state for the pausable nodes, which steps once per frame they run. A press during a hit-stop
or on a skipped frame is kept for their next frame. A press during a pause is dropped, so the button that
closes a menu doesn't also act in the game. `SceneTree::process()`, the tweens and the coroutines switch
to this state around the code of a pausable node, only while the two states can differ. In a game on
several consoles, each `input::player(n)` has a second state too, stepped from the shared inputs, so
every console keeps the same presses.

The GUI pass checks the pause alone and ignores hit-stops and slow motion, so a tap on a skipped frame
still presses its button.

A held part can't ask for the idle frame it goes on in, so `beginFrame()` asks for it. During a hit-stop
and in slow motion it asks for every frame. A paused scene asks for nothing, and a pause menu at rest
runs on idle frames.

## Decisions

**A pause covers both screens** (decided 2026-12-24). A pause menu often opens on the other screen. A
pause per screen was rejected because tweens, signals and node references cross screens, and each would
need a rule for one end being paused.

**Slow motion skips frames** (decided 2026-12-24). Pausable nodes run on one frame in `n`, so scripts that
count in pixels per frame slow down unchanged. Scaling time was rejected because every script would
multiply its speeds and counters by the scale. The cost is coarser motion: 30 steps a second at `n = 2`.

**The lid keeps its own callbacks** (decided 2026-12-24). `input::lidJustClosed()` says the same thing, but
a paused node's `process()` doesn't run to read it, and a save on the lid must not depend on the pause.
They were called `onPaused()` and `onResumed()` until pausing took that meaning.

The game saves itself on the power button, in a node callback, `onPowerButton()`, like the lid's
`onLidClosed()` (decided 2026-12-22, docs/console-plan.md C2). A flag that writes a `DL_SAVE` struct by
itself was rejected: the engine can't tell whether the game's data is worth keeping at that moment.
A signal on `os::` was rejected too: signals live in the node layer, above `os::`.

**A fixed step locked to VBlank.** Every duration in the engine is a count of frames: tweens,
timers, animations, and transitions. Fixed-point maths stays exact, and a replay gives the same
result on every run, which the tests and the replay builds rely on. A variable step with a `dt`
argument was rejected because every script would have to scale its movement by `dt` in fixed point,
and a replay would no longer repeat exactly, as the frame times differ from run to run. The cost is that an overrun slows the game down. A
catch-up loop that runs several steps per drawn frame remains possible later.

**Global transforms once per frame, after `process()`.** Computing them once costs one walk of the
tree. Godot's way, a dirty flag per node and a recomputation when a script reads the value, was
rejected because every read of a global position would first walk up to check its parents. The
cost is that `process()` sees last frame's global transforms. A `Node3D` keeps the position, rotation
and scale its global transform was built from, and the stamp of its parent's, and rebuilds it only when
one of them changed: a 3D product costs 36 64-bit multiplies and most of a level stands still. Its new
stamp lets the renderer and the physics servers rebuild what they cache from it. The comparison, not a
setter, catches the writes, as scripts, tweens and the editor write the fields directly. A `Node2D`'s
product is a third of that and is still made every frame.

**Changes at the end of the frame.** No node is destroyed, and no scene unloaded, while node code
runs, so a script can free itself or change the scene and return normally. Applying them at once
was rejected because the pass that runs the script would walk freed memory.

**Work overlaps the drawing.** The CPU computes the next frame while the hardware draws the current
one, and `present()` copies everything in VBlank. Writing to the hardware during the frame was
rejected because a change in the middle of drawing tears the picture. The cost is the rule above:
VRAM on screen waits for VBlank, and a frame's VRAM copies must fit into about 4.5 ms.

**Idle frames: the game opts in, and parts ask for their frames (C1, 2026-12-22).** The mode is
off by default. Detecting idle frames with the mode always on was rejected, because a script that
changes a node in `process()` without the engine seeing it would stop drawing, and that bug is hard
to find. Parts ask for the frame they next need, rather than keeping every frame awake while they
run, so a screen with a slow animation (the launcher's fox) is idle between its pictures. The
switch is a project setting. A setting per scene was rejected because the mode is
global and the two screens can show scenes that disagree.

**One follow-up frame after each frame that ran for a reason (C1).** `process()` interleaves engine
and game code node by node, and tweens and coroutines run after it. A script can therefore start an
animation after that node's turn, and nothing would ask for the next frame. The follow-up frame sees
the change, with `step()` 1. The cost is that each wake-up runs two frames, and a still screen goes
idle after two frames.

## Folders

- `duality/app.cpp`: the loop and the order of the passes
- `duality/frame_watch.*`: dropped frames and stage times
- `duality/nodes/tree/idle_frames.*`: which frames run with idle frames on
- `duality/nodes/tree/`: `SceneTree`'s passes, `SceneStage`, tweens, transitions
- `duality/platform/platform.h`: `pollInput`, `present`, the VBlank count
- `duality/platform/nds/platform.cpp`: `present()` on the DS, the VBlank interrupt, the line DMAs
- `duality/platform/frame_safe_allocator.h`: VRAM that waits for the next `present()`
- `duality/platform/pc/platform.cpp`: the PC host's frame pacing
