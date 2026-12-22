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
| C1 idle frames | planned 2026-12-19; decisions open |
| C2 save on the DSi's power button | planned 2026-12-19; step 1 (read the source) first |
| C3a local wireless play | step 1 probe ROM run in melonDS 2026-12-22 (branch c3a-plan; results under Steps); next: the DSi and 3DS runs |
| C3b internet play | planned 2026-12-19; after C3a, only when a game needs it |

## Decisions for the owner

Each has a recommendation; a piece starts only when its decisions are made.

1. C1: who decides that a frame is idle. Recommended: the game turns the mode on
   (`SceneTree::setLowProcessorMode(true)`, Godot's name), and the engine then skips any frame with no
   input, no running tween, animation, Timer or particle effect, and no `requestFrame()` call. Detecting
   idleness with the mode always on was rejected: a script that changes a node in `process()` without the
   engine seeing it would stop drawing, and finding that bug costs more than one call.
2. C2: whether every DSi build links duality's own ARM7 program. Today only `DSI_SYSTEM := 1` games do.
   Recommended: yes for DSi builds, once C2 works; DS builds keep BlocksDS' prebuilt one.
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
- Streamed music keeps playing: its buffer fill runs from timer 0's interrupt, outside the frame. Confirm
  in archive/architecture.md, "streaming", before relying on it.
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
2. In duality's ARM7 program, catch the press, send a FIFO message to the ARM9, and continue with the
   reset when the ARM9 answers or a time limit passes.
3. The engine writes the stores a game marked (`DL_SAVE` gets a flag, or the game connects to an
   `os` signal; decide in step 1) and answers the ARM7.
4. Measure on the DSi how long the write takes and how long the button allows. A test ROM prints the
   raw register values and the times (see the hardware rules in CLAUDE.md).

**Editor.** Project settings show whether the game saves on the power button (DSi builds only).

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
   - The host's CMD carries every player's inputs for the frames it has complete, and every few frames a
     checksum of the game state.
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
3. Transport over UDP, the lockstep layer, `LocalSession`, the lobby template, the editor's "Play 2
   instances".
4. The dswifi back end. The ARM7 program becomes `arm7_dswifi_maxmod.elf` for games that use it; measure
   the ROM and RAM it adds.
5. The example game. Checks in two melonDS windows, then the DSi and the New 3DS.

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
