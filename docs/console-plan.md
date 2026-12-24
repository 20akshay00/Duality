# Console features: idle frames, the DSi power button, wireless play (plan, 2026-12-19)

Three features that belong to the console rather than to a genre. Each is a piece of work; C3 has two
parts. docs/game-features-plan.md left wireless play out; this plan takes it up.

**One piece per session.** A session reads this file's *Status*, its own piece, and the files the piece
names. At the end it updates *Status* (one line: date, commit), records decisions on its subsystem's internals page (site/internals/), and
waits for the owner's approval to commit. Every piece follows the engine's rules in CLAUDE.md: engine,
scene file and editor in one piece, a test for new engine logic, `///` docs on everything registered, DS
costs measured in melonDS. The DSi is touched only in RAM and on its SD card, never its NAND.

## Status

| Piece | State |
|---|---|
| C1 idle frames | merged 2026-12-22 (307316ae); 3D picture stays (melonDS; DSi not checked); launcher home screen in melonDS: 257 ms of CPU a second off, 76 ms on (45 of 60 frames idle) |
| C2 save on the DSi's power button | merged 2026-12-22; 1306 tests pass, DS/PC/editor build. Seen on the DSi: a debug build's tap reaches every node and returns to dlrun (the handler goes in when the ARM9 asks: installed at start-up it kept Wi-Fi from joining). Not yet seen: a release build's press, and a game's own save in `onPowerButton()` |
| C3a local wireless play | planned 2026-12-19; decisions open |
| C3b internet play | planned 2026-12-19; after C3a, only when a game needs it |

## Decisions for the owner

Each has a recommendation; a piece starts only when its decisions are made.

1. C1: who decides that a frame is idle. Recommended: the game turns the mode on
   (`SceneTree::setLowProcessorMode(true)`, Godot's name), and the engine then skips any frame with no
   input, no running tween, animation, Timer or particle effect, and no `requestFrame()` call. Detecting
   idleness with the mode always on was rejected: a script that changes a node in `process()` without the
   engine seeing it would stop drawing, and finding that bug costs more than one call.
   **Decided 2026-12-22: the game turns the mode on, as recommended.**
1b. C1: what keeps a frame awake. **Decided 2026-12-22: parts report the frame they next need.** An
   AnimatedSprite asks for its next animation frame, a Timer for its timeout, a game for any frame
   (`requestFrameAt`); tweens, particles and transitions ask for every frame. Timers and animations
   count against a frame counter that includes idle frames. Rejected: anything running keeps every
   frame awake, which leaves the launcher's home screen (an animated fox) never idle.
1c. C1: where the switch lives. **Decided 2026-12-22: project.json's `lowProcessorMode`**, a checkbox in
   the editor's project settings; scripts can still turn it on or off (`SceneTree::setLowProcessorMode`).
   Rejected: a setting per scene file (the mode is global, and two shown scenes could disagree).
2. C2: whether every DSi build links duality's own ARM7 program. Today only `DSI_SYSTEM := 1` games do.
   Recommended: yes for DSi builds, once C2 works; DS builds keep BlocksDS' prebuilt one.
   **Decided 2026-12-22: yes, as recommended.**
3. C3: which wireless first. Recommended: local play (C3a). It needs no server and no account, runs in
   two melonDS windows, and needs no IP stack. Internet play (C3b) needs a server someone runs.
4. C3a: how consoles stay in step. Recommended: they share inputs, and every console runs the same
   fixed-point simulation (lockstep). The engine's input replay (G3) already shows that a scene played
   from the same inputs gives the same result. Sending positions from the host was rejected as the
   default: it needs per-game code for every moving thing and larger packets.
5. C3a: hardware for the check. The owner has a DSi and a New 3DS. A 3DS plays DS software in its DS
   mode, and the owner's runs homebrew (custom firmware with TWiLight Menu++, confirmed 2026-12-19).
   Open: whether local wireless works for homebrew started that way. A test ROM that hosts on one console and joins from the other answers it before
   C3a's code is written.
6. C2: how the game's data is written. Recommended: a signal, `os::powerButtonPressed`, that a script
   connects to and saves from; the engine waits until the handlers return, then lets the ARM7 reset.
   This is Godot's quit request. Rejected: a flag on `DL_SAVE` that writes the store automatically,
   because the engine can't tell whether the game's copy is in a state worth keeping (mid-move, mid-menu).
   **Decided 2026-12-22: the game saves itself, through a node callback, `onPowerButton()`, on every
   node, as the lid's `onLidClosed()`** (a signal on `os::` can't be: signals live in the node layer, above
   `os::`). It takes the lid's path: a raw input bit, app.cpp, SceneStage. Both presses are caught: the
   long one too, so our ARM7 replaces libnds' I2C handler.

## C1 Idle frames

**Goal.** When nothing on screen changes, the ARM9 does no frame work, which saves battery. The launcher
is the first user.

**What exists.** `platform::endFrame` waits with `swiWaitForVBlank()` (duality/platform/nds/platform.cpp),
which halts the ARM9 until the vertical blank interrupt. The ARM9 already sleeps between frames; what it
spends is the frame itself: `process()`, physics, the renderer's lists, the VBlank copies.

**Design.**
- With the mode on, the main loop still wakes at each vertical blank, reads input, and checks the
  conditions in decision 1. If none holds, it goes back to waiting. An idle frame costs a key scan and a
  few flag reads; measure it.
- The 2D engines redraw from VRAM every refresh, so the picture stays. For 3D, check in melonDS and on
  the DSi whether the last rendered frame stays without a new buffer swap. If it does not, an idle frame
  sends the last geometry list again (a DMA copy of a list the engine already holds).
- Streamed music keeps playing: checked 2026-12-22, its ROM reads run in `audio::update()` in the main
  loop, so an idle frame still calls `audio::update()`.
- Timers and tweens count real time: after idle frames, the first frame's delta covers the gap.

**Editor.** The root node's inspector gets the setting (scene file: a tree property). The PC host's
resource monitor shows idle frames per second.

**Checks.** A test: a still tree skips `process()`, a key press wakes it, a running tween keeps it awake.
In melonDS, the ARM9's busy time per second on the launcher's home screen, before and after.

## C2 Save on the DSi's power button

**Goal.** A press of the DSi's power button lets the game store its `DL_SAVE` data before the console
resets or turns off. Save files are already safe against power loss (duality/save/save.h: a temporary
file, a rename, a backup and checksums), so C2 rescues progress that was not yet saved. The original DS
has a slide switch that cuts power, so C2 is DSi only.

**What exists.** libnds 2.0's ARM9 headers have no power-button callback (`setPowerButtonCB` from older
libnds is gone). The DSi's power-management chip reports the button through an I2C interrupt to the
ARM7 (`I2CREGPM_PWRIF`, `IRQ_I2C` in libnds' headers). duality links its own ARM7 program for
`DSI_SYSTEM` games (duality.mk; duality/platform/nds/arm7/).

**Steps.**
1. Read BlocksDS' libnds ARM7 source for its I2C handler: what a short and a long press do, and whether
   the ARM7 can hold off the reset. Record the answer here before writing code.
   **Answer (2026-12-22, libnds v2.0.1, read from `libnds7.a`'s disassembly; its source isn't installed).**
   In DSi mode `irqInit()` installs `i2cIRQHandler` on `IRQ_I2C`. It reads MCU register 0x10
   (`I2CREGPM_PWRIF`): bit 1 (power off, the long press) calls `systemShutDown()` at once, with no hook;
   bit 0 (reset, the short press) calls the callback from `setPowerButtonCB`, or `systemReboot()` (MCU
   0x70 = 1, then 0x11 = 1) when there is none. Our ARM7 (third_party/blocksds_arm7/main.c) sets a callback
   that ends its main loop; `_exit(0)` then asks the ARM9 to return to the loader when a bootstub is
   present (TWiLight Menu++, hbmenu), else reboots. So software holds off a short press as long as it
   likes: the reset happens only when our ARM7 acts. A long press is handled the same way only if our
   ARM7 replaces the handler (`irqSetAUX(IRQ_I2C, ...)` after `irqInit()`). The source can't say
   whether the MCU cuts power by itself after a time limit; step 4 measures that.
2. In duality's ARM7 program, catch the press, send a FIFO message to the ARM9, and continue with the
   reset when the ARM9 answers or a time limit passes.
3. The engine writes the stores a game marked (`DL_SAVE` gets a flag, or the game connects to an
   `os` signal; decide in step 1) and answers the ARM7.
4. Measure on the DSi how long the write takes and how long the button allows. A test ROM prints the
   raw register values and the times (see the hardware rules in CLAUDE.md).
   **Answer (2026-12-22, the owner's DSi, hardware_probes/power_button/: its ARM7 never acts on a
   press; the PC read the log over Wi-Fi, listen.py).** Register 0x10 first reads 0x08 (bit 3) when the
   button goes down, then 0x01 on release after a tap (150 ms later), or 0x02 once it is held (420 ms
   after it went down). After a tap the chip waits for the ARM7: still on 28 s later (the probe's
   ms counter wraps at 128 s and cut the watch short; the PC's clock gave the 28 s). After 0x02 the
   chip cuts the power by itself 3.3 s later (the PC last heard the DSi then; ±0.1 s). A 4 KB save
   (write a temporary file, rename) took 15-23 ms, 23 ms right after a press. So the 3 s limit holds
   for both: it only guards against a stuck ARM9, and a save needs a frame or two.

**Editor.** Project settings show whether the game saves on the power button (DSi builds only).
With decision 6 (a callback) there is nothing to set: the editor's reference documents
`onPowerButton()` from its `///` block, and Play on the PC host presses the button with F8.

**Risks.** If the chip cuts power after a fixed time whatever the ARM7 does, a long write may not
finish; the save then stays at its last good copy. Under Unlaunch and TWiLight Menu++, check where a
short press returns to.

## C3a Local wireless play

**Goal.** Two to sixteen consoles play one game over the DS's local wireless, without an access point.

**What exists.** dswifi 2.x (BlocksDS) offers a host mode for up to 15 clients, with fixed-size packets
each way every frame (`Wifi_MultiplayerHostMode`, `Wifi_MultiplayerClientMode`). Local play works only
with Wi-Fi started in DS mode; a DSi game starts it that way (`WIFI_DS_MODE_ONLY`). `WIFI_LOCAL_ONLY`
leaves out the IP stack and its heap, which fits the engine's no-heap rule. The remote run
(docs/learning/remote-run.html) already links dswifi in debug builds; dswifi takes timer 3.

**Design.**
- A node, `LocalSession`: host or search, a list of hosts found, peers, signals for a peer joining and
  leaving, and the frame's packet.
- With lockstep (decision 4), each console sends its input for frame N; the scene runs frame N once all
  inputs arrive. A late packet stalls every console for a frame, which shows as a dropped frame.
- The ARM7 program becomes `arm7_dswifi_maxmod.elf` for games that use it; measure the ROM and RAM it
  adds.

**PC host and editor.** Two PC hosts on one machine talk over UDP on localhost, standing in for the radio
(tooling stays PC-side). The editor's Play gets "Play 2 instances". A test runs two trees in lockstep from
recorded inputs and compares them.

**Checks.** Two melonDS windows (melonDS emulates local wireless between its instances; confirm with the
installed version), then the DSi and the New 3DS.

## C3b Internet play

Later, only when a game needs it. dswifi's internet mode gives sockets (IPv4, IPv6) over an access point;
in DSi mode it joins WPA and WPA2 networks with a password. It needs the IP stack, which runs in an ARM9
thread that runs only when the main loop yields (the remote run's `debug_link::waitForVBlank` does this),
and it allocates on the heap at start-up. Open questions: which server, and whether the owner's network
works (the DSi cannot join WPA2-Enterprise networks such as eduroam; the remote run uses a Windows hotspot).
