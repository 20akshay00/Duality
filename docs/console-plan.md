# Console features: idle frames, the DSi power button, wireless play (plan, 2026-12-19)

Three features that belong to the console rather than to a genre. Each is a piece of work; C3 has two
parts. docs/game-features-plan.md left wireless play out; this plan takes it up.

**One piece per session.** A session reads this file's *Status*, its own piece, and the files the piece
names. At the end it updates *Status* (one line: date, commit), records decisions on its subsystem's internals page (site/internals/), and
waits for the owner's approval to commit. Every piece follows the engine's rules in AGENTS.md: engine,
scene file and editor in one piece, a test for new engine logic, `///` docs on everything registered, DS
costs measured in melonDS. The DSi is touched only in RAM and on its SD card, never its NAND.

## Status

| Piece | State |
|---|---|
| C1 idle frames | merged 2026-12-22 (307316ae); 3D picture stays (melonDS; DSi not checked); launcher home screen in melonDS: 257 ms of CPU a second off, 76 ms on (45 of 60 frames idle) |
| C2 save on the DSi's power button | merged 2026-12-22; 1306 tests pass, DS/PC/editor build. Seen on the DSi: a debug build's tap reaches every node and returns to dlrun (the handler goes in when the ARM9 asks: installed at start-up it kept Wi-Fi from joining). Not yet seen: a release build's press, and a game's own save in `onPowerButton()` |
| C3a local wireless play | step 1 probe run in melonDS 2026-12-22 (results under Steps; DSi and 3DS runs open, they set D); step 2 checksum and test done 2026-12-24 (branch c3a-plan); step 3a, the input exchange and the PC's UDP link, done 2026-12-24; step 3b, `LocalSession` and `input::player(n)`, done 2026-12-24, played by two PC programs; step 3c, the lobby template and two-player Play in the editor, done 2026-12-24; step 4a, `LocalLink` fitted to the radio, done 2026-12-24; steps 4b (the build), 4c (the radio) and 4d (5 minutes in melonDS) done 2026-12-24; step 5a, the example game `examples/pond_hockey`, written 2026-12-27 and played by two PC programs (branch c3a-air-hockey); 5b, its sounds and two melonDS consoles, done 2026-12-28; next: step 4e, on the DSi and the 3DS, which needs the owner. Open: what a session does in a debug build (4b) |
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
   **Decided 2026-12-22: local play first.**
4. C3a: how consoles stay in step. Recommended: they share inputs, and every console runs the same
   fixed-point simulation (lockstep). The engine's input replay (G3) already shows that a scene played
   from the same inputs gives the same result. Sending positions from the host was rejected as the
   default: it needs per-game code for every moving thing and larger packets.
   **Decided 2026-12-22: lockstep, with a fixed input delay of D frames.** Rejected: rollback (GGPO),
   which keeps about ten copies of the game state and can run up to eight frames of the game in one
   frame; neither fits a 67 MHz ARM9 with 4 MB.
5. C3a: hardware for the check. The owner has a DSi and a New 3DS. A 3DS plays DS software in its DS
   mode, and the owner's runs homebrew (custom firmware with TWiLight Menu++, confirmed 2026-12-19).
   Open: whether local wireless works for homebrew started that way. A test ROM that hosts on one console and joins from the other answers it before
   C3a's code is written.
   **Decided 2026-12-22: the probe comes first** (C3a step 1), in melonDS, then on the DSi and the 3DS.
6. C3a, decided 2026-12-22:
   - A new example game shows it; no existing game needs it yet.
   - Designed for 2 to 4 players; 16 must still work.
   - Players join only in a lobby, which is a template a game copies in (`templates/`).
   - A checksum mismatch stops the game with a message in every build, release included.
   - Download Play (one cartridge, several consoles) is out of scope: every console runs the ROM from its
     own SD card. Homebrew can't carry the signature the receiving console checks.
7. C2: how the game's data is written. Recommended: a signal, `os::powerButtonPressed`, that a script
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
   raw register values and the times (see the hardware rules in AGENTS.md).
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

**Goal.** Two to four consoles (sixteen at most) play one game over the DS's local wireless, without an
access point. Every console has the ROM on its own SD card.

**What exists.** dswifi 2.x (BlocksDS) has a host mode for up to 15 clients. Facts from its source
(github.com/blocksds/dswifi, read 2026-12-22):
- An exchange is a CMD packet from the host to all clients, then a REPLY from each client
  (`Wifi_MultiplayerHostCmdTxFrame`, `Wifi_MultiplayerClientReplyTxFrame`). Each send of a CMD starts one
  exchange; there is no fixed rate. The SDK's example sends one per frame. A queued REPLY replaces an
  unsent one.
- Sizes are set when the host starts. Worked out from the source's buffer limits, not tested: at most
  276 bytes host to client and 227 bytes client to host.
- The hardware retries a CMD up to 7 times. Nothing in dswifi notices a client that stops answering:
  the game must time it out.
- Packet handlers run in an interrupt: they may only copy into a fixed buffer.
- Separate one-off packets (`...DataTxFrame`) suit lobby messages. `Wifi_MultiplayerAllowNewClients(false)`
  closes the lobby (it takes 1 or 2 frames). Don't change channel once clients join.
- On a DSi, local play always runs in DS mode. `WIFI_LOCAL_ONLY` leaves out the IP stack and its heap
  (over 100 KB), which fits the no-heap rule. The remote run already links dswifi in debug builds; dswifi
  takes timer 3.

The engine steps the game by frames (`process()` has no delta) and replays scenes exactly (G3), which
lockstep needs. C1's frame counter keeps timers in frames too.

**Design.** Three layers, each unaware of the one above:
1. **Transport**: fixed-size packets to and from peers. Two back ends: dswifi on the DS, UDP on
   localhost on the PC host. Godot's `MultiplayerPeer` has this shape; borrow its names
   (`peer_connected`, `peer_disconnected`, `get_unique_id()` with the host as 1, `CONNECTION_*`
   status, `refuse_new_connections`). Not borrowed: `@rpc` and the synchronizer and spawner nodes, which
   copy state, not inputs, and need the heap.
2. **Lockstep**:
   - A console's input for a frame is its input actions as a bit mask, plus the stylus position.
   - Input read on frame N is used on frame N + D. Each REPLY carries the client's inputs not yet
     acknowledged (Doom resends the same way), so a lost REPLY costs no stall while the delay covers it.
   - The host's CMD carries every player's inputs for the frames it has complete. Every 16th frame each
     client's REPLY carries a checksum of its game state; the host compares it with its own and tells
     every console to stop if they differ.
   - A frame runs only when all its inputs have arrived (Doom's `lowtic`), never on a timer. A late frame
     stalls every console, which shows as a dropped frame. A fixed D is chosen over one that changes:
     the Age of Empires article found steady latency matters more than low latency.
   - The host counts frames without a REPLY from each client. Past a limit (to be measured), the client
     has left: it gets neutral input and `peer_disconnected` fires.
   - The start message carries the scene, the seed for `Random::game()`, and each player's number.
   - On a checksum mismatch the game stops with a message saying the frame. Debug builds also keep the
     last frames' checksums and inputs, to replay the difference on the PC.
3. **`LocalSession` node**: host, or search and join; the hosts found; peers; the signals above. Games
   use only this layer. While a session runs, idle frames (C1) are off.

**What must not reach game state** in a networked game: `os::` values (clock, owner, battery, lid), the
microphone unless it is sent as input, and any randomness but `Random::game()`. Cosmetic randomness
keeps its own generator, as particle emitters already do, so it can't change how many times
`Random::game()` is called.
The checksum covers more than positions (Doom's single coordinate missed most differences).

**Templates and example.** `templates/lobby/`: host or join, the list of hosts, the players, start.
A new example game uses it.

**Steps.**
1. Probe ROM (`hardware_probes/local_wireless/`, plain libnds): hosts on one console, joins from the other,
   prints round trips in frames, lost packets and the largest sizes that work. Run it in two melonDS
   windows (this also checks that melonDS emulates local wireless between its windows), then DSi as
   host with the 3DS joining, and the other way round. The result sets D.
   **melonDS 1.0, 2026-12-22** (two instances in one process, System > Multiplayer > Launch new
   instance; two consoles; about 1600 exchanges per run):
   - dswifi refuses a REPLY of 228 bytes; 276 / 227 is accepted. The limits hold.
   - 64 / 64 and 128 / 128: no packet lost or damaged. Every REPLY echoed the CMD sent one frame
     before. The only gap without replies (3 or 4 frames) came while the client joined.
   - 276 / 227 and 276 / 226: about half the REPLYs arrive with 2 to 8 wrong bytes, always starting at
     offset 218 to 224; header and number are right. At 276 / 226 the client also lost 17 to 29 CMDs and
     saw 11 to 21 damaged. Whether this is melonDS or dswifi is open; the DSi run decides it.
   - Joining takes 5 frames after the host is found.
   Still to run: DSi and 3DS (the probe now starts with 128 / 128; SELECT reaches 276 / 227).
2. A test: two scene trees in one process, fed recorded inputs with a delay, comparing checksums. No
   radio.
   **Done 2026-12-24** (tests/nodes/lockstep/test_state_checksum.cpp). The checksum
   (duality/nodes/lockstep/state_checksum.h) covers every node's type and child count, every registered
   property, own and inherited, and `Random::game()`'s position; pointer-valued properties are left out.
   **Decided 2026-12-24:** every registered property is covered (a script's `DL_FIELD`s with no list
   of their own; a plain member is not), except nodes in the group `local_view` and everything under
   them: each console's own camera and HUD, which differ by design. Rejected: covering only fields a
   script tags `@sync`, because a forgotten tag drifts silently, while a forgotten `local_view` stops
   the game on its first frame. The test finds an extra `Random::game()` draw and a position 1/4096 off on the
   frame they happen. In one process, each console swaps its own `Random::game()` in while it steps;
   tweens and coroutines are global, so the test's scene uses neither. Its frame cost on the DS is
   measured in step 4.
3. In two parts:
   - **3a, done 2026-12-24.** The lockstep layer (duality/nodes/lockstep/input_exchange.h) makes and
     reads the packets and leaves sending to its caller, so the tests run it over a link that loses,
     delays and reorders packets. The PC's transport (duality/platform/pc/local_link/udp_link.h) finds
     hosts, joins and carries packets over UDP on 127.0.0.1. Tested with 2, 3, 4 and 16 consoles in one
     process, no radio and no window; nothing in a game uses it yet.
     A client repeats its inputs until the host sends them back in a complete frame, and that frame's
     number is its acknowledgement, so no message exists only to acknowledge. The host names the players
     present on each frame, so one who leaves does so on the same frame everywhere. Packets stay under
     128 bytes, the size that ran clean in melonDS: a client's is at most 64, and the host's holds
     one frame of 16 players or four of 4.
     Changed from the design: only the host compares checksums (above), so one place decides and all
     consoles report the same frame and player.
     For 3b: the silence limit counts from the exchange's start, so consoles must all have loaded the
     scene before it starts.
   - **3b, done 2026-12-24.** `input::player(n)` (duality/core/input/player_input.h), `LocalPlay`, the
     console's session from the lobby to the end (duality/nodes/lockstep/local_play.h), the
     `LocalSession` node over it, and their place in the frame loop (site/internals/frame.md).
     **Decided 2026-12-24:** a script reads a player's input as `input::player(n).held("jump")`. Alone,
     player 0 is this console, so the same script works without a session. Godot has no such call: its
     `Input` knows only the local machine, which is enough there because it sends state, not inputs.
     The session is the console's, not the node's, because the lobby's scene is unloaded when the game's
     starts. The signals are named after players, as `input::player` is (`playerLeft`, not
     `peer_disconnected`). The lid does nothing during a game: `onLidClosed()` on one console would make
     its game differ.
     Checked with two PC programs playing input scripts: same positions, dice and button presses at the
     end; a scene that reads `input::held` stops both, at the same frame.
     Cost in every DS game, used or not (examples/rebound, 2026-12-24): 8 KB of code and 6 KB of data.
     Step 4 should see whether a game without a `LocalSession` can leave it out.
   - **3c, done 2026-12-24.** `templates/lobby/` (Templates > Local play > Lobby): one list on the bottom
     screen whose rows are what there is to choose now (host or join, the hosts found, the players), with
     Start on the host once somebody has joined. The editor's Play has "Two players (two windows)" for the
     PC host: the game twice, side by side, started with `--player 1` and `--player 2`, which are two
     consoles (their own owner's name and, for the second, their own saves). The first has the Remote
     tree and the sound, and Play ends with it.
     Checked with two PC programs going from the lobby into a game by input scripts, and by their
     captured pictures.
4. The dswifi back end, `duality/platform/nds/local_link/` (planned 2026-12-24, nothing written yet). The
   probe (hardware_probes/local_wireless/source/main.cpp) holds the working call order for hosting,
   scanning and joining; start from it. Before relying on the facts under *What exists*, compare them with
   the installed library: they were read from GitHub's source, and the installed header
   (`dswifi_version.h`) says 0.4.2.
   - **4a, done 2026-12-24.** `LocalLink` has two ways to send, as the radio does: `sendFrame`, once a display
     frame (the host's reaches every client in one call; on the DS a CMD, and a client's a REPLY), and
     `sendMessage`, to one player (dswifi's `...DataTxFrame`). Both take 128 bytes at most. dswifi doesn't
     check a message's size and doesn't document a limit, so messages stay at the size that ran clean.
     The names of 16 players don't fit in that: the roster goes in packets of 11 names with a version
     number, and the start message, now without names, counts only for a client that holds every name of
     its version (a scene may show the names, and the checksum covers a `Label`'s text). Tested with 13
     players, one of whose links loses two packets in three.
   - **4b, done 2026-12-24.** The build. **Decided 2026-12-24:** a game with a `LocalSession` in a scene gets Wi-Fi
     by itself, and the others get none of it. The converter finds the node (scripts derived from
     it too) and the generated scenes.cpp then calls `dlStartLocalPlay()`. nodes/lockstep/ and the radio are
     linked as a library, which the linker takes only for that call. A game without a session is
     about 15 KB smaller than before (examples/rebound).
     The ARM7 program is duality's own, `arm7_local_play.elf`, because of the radio's sleep (4c).
     **Open:** a debug build. Its radio is the PC link's, so for now a session there ends at once as
     `Unavailable`, with a line in the log. Handing the radio over for the session and taking it back
     afterwards isn't possible with dswifi 0.4.2 in melonDS, which never starts twice (4c).
   - **4c, done 2026-12-24.** `RadioLink` (duality/platform/nds/local_link/). Two bytes in front of each
     packet, a mark and the size, tell a cut-short or foreign packet from ours. What dswifi 0.4.2 turned out to do,
     in melonDS:
     - Its work runs in a thread, not an interrupt, and `swiWaitForVBlank` stops that thread. So the frame's
       wait yields while the radio is in use (duality/platform/nds/vblank_wait.h).
     - After `Wifi_DisableWifi` the radio never comes on again, and after `Wifi_Deinit` a second
       `Wifi_InitDefault` never returns. So dswifi starts with the first session and stays on, idle
       between sessions.
     - The host's radio could go to sleep for good as a player joined, in about 1 try of 4. dswifi leaves
       the hardware's sleep after a beacon switched on, and a frame sent just after a beacon triggers it.
       Our ARM7 program switches it off (duality/platform/nds/arm7/radio_awake_arm7.c). With that, 20 joins of 20
       worked.
     - The inputs must leave before the frame runs, not after it: sent after, the game ran at 40 fps with
       `inputDelay` 3, and sent before, at 60.
   - **4d, done 2026-12-24** (melonDS, two consoles, a throwaway game from `templates/lobby` with 80 moving
     nodes, scripted buttons on both, `inputDelay` 3). 18,000 frames
     took 18,022 VBlanks, and the checksums of the two consoles, printed every 600 frames, were equal each time.
     The host saw the client leave 4 frames later and played on; the client was told the game had
     ended about 2 seconds after the host left. Both could then play again without restarting.
     On a PC too busy to run both emulators at full speed, frames were dropped (about 5 % while the
     tests ran beside them), and the game stayed in step.
     Costs on the ARM9: sending and receiving 0.08 ms a frame (at most 0.27), the end of a frame 3 us, and
     with the checksum, every 16th frame, 1.3 ms (about 82 nodes). dswifi's own thread isn't in these
     numbers. A game with a session is about 125 KB larger in the ROM (90 KB on the ARM9, 33 KB on the
     ARM7), and takes about 140 KB of main RAM, of which 45 KB is heap taken by the first session.
   - **With pausing (E1), 2026-12-24.** Merged with main, `input::player(n)` keeps a press made during a
     hit-stop or on a slowed frame, as `input::` does, and a game starts unpaused at normal speed whatever each
     console did before. melonDS, 3,600 frames with hit-stops, slow motion and pauses: equal checksums, 60 fps.
   - **4e. The DSi and the 3DS** (needs the owner): the probe first, which sets the default `inputDelay` and the
     packet sizes, then 4d's game.
5. The example game, `examples/pond_hockey`: air hockey on a frozen pond, one table over both screens.
   **Decided 2026-12-27:** alone, a player meets a simple computer opponent; the paddle follows the stylus
   only; the table is rendered a second time from player 1's side, so that shadows fall the same way on both
   consoles and one set of sprites fits both.
   - **5a, written 2026-12-27.** Every console holds the same table, and `PondView` (group `local_view`) shows it
     from its own player's side. The lobby is the template with a row for the computer, which also takes
     over from a player who leaves. Checked with two PC programs: the puck came to rest at the same place on both,
     and each side can leave. melonDS, one console against the computer: no frame dropped, 87 ms of CPU a
     second.
   - **5b, sounds and two melonDS consoles, 2026-12-28.** `Puck` announces its hits by signal, and `PondView` plays
     them, so that left and right are the player's own on both consoles. The sounds are made by
     `sounds/make_sounds.py`. Two PC programs, sound measured: the same hits on both, with left and right
     swapped. Two melonDS consoles, a host and a joiner with scripted styluses: 2,800 frames of
     play, no mismatch, and no frame dropped after the first second of the match; 2.4 to 2.8 ms of ARM9 work a
     frame. The emulator ran at about 35 fps on a busy PC. The goal and end sounds were checked only on the
     PC host.
     The owner listened on the PC: fine. Open: the DSi and the New 3DS (with 4e).

**Read for ideas only** (name them in CREDITS.md's "Referenced" when the code lands): dswifi's
`local_multiplayer` example in the BlocksDS SDK, Doom's `d_net.c` (linuxdoom-1.10), "1500 Archers on a
28.8" (Bettner and Terrano, 2001), GGPO's developer guide (the reason for rejecting rollback), Godot's
`MultiplayerPeer`.

## C3b Internet play

Later, only when a game needs it. dswifi's internet mode gives sockets (IPv4, IPv6) over an access point;
in DSi mode it joins WPA and WPA2 networks with a password. It needs the IP stack, which runs in an ARM9
thread that runs only when the main loop yields (the remote run's `debug_link::waitForVBlank` does this),
and it allocates on the heap at start-up. Open questions: which server, and whether the owner's network
works (the DSi cannot join WPA2-Enterprise networks such as eduroam; the remote run uses a Windows hotspot).
