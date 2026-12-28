# The PC host and its models of the DS hardware

The PC host runs a game in an SDL3 window on Windows or Linux, built with `build pc`. It is the
PC's half of the platform interface (`platform/platform.h`, `platform/os.h`), and it runs the same
engine and game code as the DS. Below the platform interface it does not translate the game into
PC graphics. It models the DS's display and sound hardware in software and draws what that model
produces. A frame that the renderer describes wrongly looks wrong on the PC too, and a game that
fits on the PC host fits on the DS.

The host gives development what the DS lacks: a debugger, AddressSanitizer and UBSan traps, unit
tests, scene files reloaded while the game runs, a resource monitor, and replays with no window.

## The platform

The build links exactly one implementation of the platform interface, so the calls are plain
function calls with no virtual dispatch. `platform/pc/` holds the PC's:

- `platform.cpp`: the window, events and key mapping, frame timing, the pause, step and lid keys,
  and replays. A frame lasts 1/59.83 s on a high-resolution clock, the DS's refresh rate.
  The window's picture changes with the PC monitor's refresh, so that motion doesn't tear. On a 60 Hz monitor
  one picture stays for two refreshes about every 6 seconds.
- `audio.cpp`: Maxmod's headless player with the same soundbank, plus the chip-sound mixer.
- `microphone.cpp`, `storage.cpp`, `rom_files.cpp`, `os.cpp`: the console's services. ROM files are
  read from `build/nitrofs/` in the game's folder, and save files go to SDL's preference folder
  for the game (`DUALITY_SAVE_DIR` overrides it).
- `panic.cpp` and `crash_report/`: the crash screen, and a crash handler that writes a report using
  system calls only, with no heap, stdio or SDL.
- Stand-ins for the DSi's system controls. The Wi-Fi switch is a flag, and a restart into another
  program prints what the DSi would do and quits.

Only this folder includes SDL. The models in `ds_display/` and `ds_sound/`, the input-script
recorder and the crash report stay free of SDL, so the tests and the editor compile them on their
own.

## The display model

`DisplayEmulator` (`platform/pc/ds_display/display_emulator.h`) holds the DS's VRAM, palettes, OAM
and registers, as the DS would after `present()`. It composes both 2D engines line by line,
reading every register back from each line's entry in the line table, so windows, line effects,
blending and mosaic look as they do on the DS. It enforces the same limits: 128 sprites and 32
matrices per screen, the VRAM the recipe gives, and the palette slots.

It also keeps the same frame-safe books of VRAM as the DS (`platform/frame_safe_allocator.h`,
`platform/vram_write_queue.h`). A write into blocks that the shown frame uses is logged. On the DS
such a write shows as a torn or wrong frame, and only on hardware, since melonDS does not show it
either. The log finds it on the PC.

The 3D hardware is modelled as a chain: `GeometryEngine` reads the frame's `GeometryList`, word for
word as the DS's DMA sends it, and produces a `PolygonList`, which `RenderingEngine` draws into the
main engine's BG0. The geometry engine follows GBATEK's rules, works in the hardware's fixed point,
and truncates where the hardware truncates. Where GBATEK is silent, the model makes a documented
choice, and the 3D walkthrough lists the known differences. The tests compare its pixels with
melonDS captures.

## The sound model

`PsgChannel` (`platform/pc/ds_sound/psg_channel.h`) models the square and noise channels after
GBATEK, and the host adds them to headless Maxmod's mix at the level a full-scale effect has.
Streamed music uses the engine's own decoder, mixed into the SDL output.

## Tools around the game

The tools live in `duality/pc_tools/`, above the asset pipeline and below the editor. The platform
cannot include a layer above it, so it calls hooks (`platform/pc/pc_tool_hooks.h`) that
`pc_tools::install` fills in from `main.cpp`.

- F4 opens the resource monitor, a second window in Dear ImGui with every counter against its
  capacity (sprites, VRAM blocks and their owners, palette slots, scene memory, pools, sound, frame
  stage times). The counters come from the engine's own allocators and books, so they are exact,
  except node sizes, which are the PC's.
- Scene reloading: every scene file is converted at start-up with the same code as dlscene and
  polled a few times a second. A changed file replaces its scene's data, and the running scene
  restarts at the end of the frame. A file with errors shows them over the game, and the scene
  keeps running.
- F2 draws collision shapes, F3 opens and closes the lid, F5 restarts, F6 pauses and F7 steps
  one frame. The engine runs a fixed step, so a step is exact.
- The Remote tree (`--remote`): the editor reads the running game's tree over the host's
  standard input and output, and live edits go through the registry's setters between frames. The host
  also reports its scenes and its window's place, which the editor passes back (`--scene`,
  `--scene-other`, `--window X Y W H`) when it restarts the game after a script is saved.

## Replays

`--input SCRIPT` plays an input script in place of the keyboard and mouse, through the same
`RawInput` that the keyboard fills, so the game cannot tell the difference. A script is lines of
frames and what is held, such as `0-59 Right` or `240-250 touch 40 96 -> 200 96`. `--frames N` quits
after N frames, `--capture F1,F2 PATH` saves both screens at those frames as PNG files, `--print
NODE:PROPERTY` writes a property when the host quits, and `--record FILE` writes a person's play as
a script. A replay's window is hidden, its frames run as fast as the PC can go, it has no sound, and
a panic exits with code 2 instead of waiting at a message box. A capture past the replay's last frame is an
error, because frames count from 0. On Windows `run replay ARGS` in a game's folder builds the game and passes
these arguments and the exit code through. It keeps the replay's saves in `build/replay-saves`, emptied
first, so a replay always starts the same and leaves the player's saves alone; `DUALITY_SAVE_DIR` picks
another folder. With the environment variable
`DUALITY_AUDIO_DUMP` naming a file, a replay mixes one frame's sound per frame into it (raw signed 8-bit
stereo at 32,768 Hz), so a script can check levels and panning without a sound device. The same script format plays on the
DS in a replay build (`build REPLAY=`).

## Stepping

With `--step` a program plays the game. The game stands still until a line of JSON on its standard input asks
for something, and each request is answered by one line on its standard output; everything else the host prints
goes to standard error. `run step ARGS` in a game's folder builds the game and starts it this way.

| Request | Does |
|---|---|
| `{"ask":"step","frames":30,"hold":"A Right"}` | runs 30 frames with those buttons held, and answers with the last frame's number and the scenes running |
| `{"ask":"nodes","type":"Enemy","properties":["position"]}` | lists the nodes of a type and of those derived from it, with those values |
| `{"ask":"node","path":"Hud/Score","properties":["text"]}` | one node's values; all of them without `properties` |
| `{"ask":"set","path":"Boat","property":"position","value":[128,360]}` | changes a value through its setter |
| `{"ask":"tree"}` | the whole node tree |
| `{"ask":"capture","path":"build/look"}` | saves both screens as build/look.png |
| `{"ask":"quit"}` | quits, as the end of the input does |

`hold` is written as in an input script, so `touch 40 96 -> 200 96` drags the stylus over the step's frames.
`--record FILE` saves what was played as an input script, without what `set` changed. The seed is fixed as in a
replay, so the same steps give the same game. With `--show` the window is visible and the game keeps the DS's
speed. A panic ends the host with exit code 2 and its message on standard error.

`tools/replay_test.sh` plays the look test's walk in steps, replays the recording, and checks that both end
exactly where the plain replay does.

## Two games side by side

Games running on one PC find each other as consoles do over local wireless
(`duality/platform/pc/local_link/udp_link.h`). `--player 1` and `--player 2` make them two consoles:
the owner's name becomes "Player N", the windows sit left and right of the screen's middle, and
player 2 has a save folder of its own. The editor's Play passes them when "Two players" is ticked. A
replay that is connected runs at the DS's speed, not as fast as it can, because each program waits for
the other's input.

## Decisions

**A model of the hardware.** The host draws by imitating the DS's hardware from the same
`DisplayState` and command list. Drawing the nodes with the PC's own graphics API was rejected
because the PC would then show pictures the DS cannot make, and limits such as 128 sprites a
screen would go unchecked. The cost is the models' code, which must follow the hardware's rules and
its fixed point, and is checked pixel by pixel against melonDS.

**Small differences are noted, not chased.** GBATEK does not document every precision point of the
3D hardware, and the DS's edge walking is undocumented. The model chooses a rule for each such point
(coverage by pixel centres with the top-left rule, for example), and differences found against
melonDS go into a list of known differences instead of being reverse-engineered.

**Tooling costs the DS nothing.** What only the tools need is kept on the PC side. The renderer
writes which node owns each sprite only into a record the monitor hands it, which is a null pointer
on the DS, and the PC host's audio logs the effects. Keeping these books in the engine was rejected
because they would take RAM and time on every DS build.

**Hidden replays.** A replay drives the game with no window in focus and nothing injected into the
desktop, so it can run beside other work and in the tests. `tools/replay_test.sh` replays the look
test, rather than a game kept only for the test.

**A stepped game talks over standard input and output.** The program that steps it starts it and ends it, so
nothing is left running. A background game that separate commands connect to was rejected: it needs a port and
cleaning up, and a moment in a game can be reached again by replaying up to it. The requests are the Remote
tree's messages (`duality/pc_tools/remote_messages.h`) with a few more, and a step's input is read by the input
script's own reader, so a step and a replay can't differ.

## Folders

- `duality/platform/pc/`: the platform, `main.cpp`, crash handling, the input-script recorder
- `duality/platform/pc/ds_display/`: `DisplayEmulator`, `GeometryEngine`, `RenderingEngine`
- `duality/platform/pc/ds_sound/`: the tone and noise channels
- `duality/pc_tools/`: the resource monitor, scene reloading, collision shapes, node values, the Remote tree, stepping
- `duality/core/input/input_script.h`: the input-script reader shared with the DS
- `tests/platform/`: the models' tests, with melonDS captures
