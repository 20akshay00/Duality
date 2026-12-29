# platform/nds

The DS and DSi half of the platform interface (`platform/platform.h`, `os.h`), over BlocksDS's libnds.
This folder is the only place libnds, Maxmod, dswifi and FatFs are included. The PC twin is
`platform/pc/` (its AGENTS.md); the rules both obey are in site/internals/testing.md, "The hardware rules".
Walkthroughs: docs/learning/ds-video.html, compositor.html, 3d.html (sections 4 and 6).

## Parts

- `platform.cpp`: the display. Start at `init()` and `present()`; the comment above each block
  (VRAM layout, DMA channels, line tables, dual-screen 3D, the echo) explains it.
- One file per other service: `audio.cpp` (Maxmod; recorded music as a PCM stream), `microphone.cpp`,
  `storage.cpp` (save files on the SD card or a flashcart), `rom_files.cpp` (NitroFS), `os.cpp`,
  `programs.cpp` (`os::startProgram`), `panic.cpp` (the crash screen), `main.cpp` (the entry point).
- `arm7/`: the ARM7's half of the DSi's system controls (Wi-Fi switch, warm reset, the power
  button), linked into duality's own ARM7 program with `DSI_SYSTEM := 1` (`CONSOLE := DSi` sets
  it). A game with local wireless play has that program too, with `radio_awake_arm7.c`: without it the
  host's radio can sleep for good. Plain C; the FIFO channels are in its header. Its I2C handler replaces libnds' one only when the
  ARM9 asks (`programs.cpp`): installed at start-up it kept Wi-Fi from joining.
- `dsi_link/`: the DSi's end of the Wi-Fi link (docs/learning/remote-run.html), built only with `DL_LINK`
  (`build DEBUG=1`, and dlreceive, which adds `DL_RECEIVER`). `debug_link.h` is what the platform calls;
  `resident_loader.h` also serves `DL_START_PROGRAMS`. The PC's end, the messages and
  dlreceive's screens are in the repository's top `dsi_link/`.
- `local_link/`: `RadioLink`, local wireless play over dswifi, behind `platform/local_link.h`. Linked
  only into a game with a `LocalSession` in a scene (duality.mk, `LOCAL_PLAY_LIB`).

## Invariants

- The frame: game code runs while the hardware draws the last frame. `present()` writes RAM copies,
  stages the line tables, starts the 3D list's DMA, waits for VBlank, then copies registers, OAM,
  palettes and tiles. Anything that changes the shown picture waits for VBlank (`vram_write_queue.h`,
  `frame_safe_allocator.h`); the queued VRAM rewrites have a byte budget per VBlank.
- The VBlank interrupt (`vblankLines`) arms the HBlank DMAs from the last tables `present()` handed
  over, every frame, even one the main loop misses. Without that arming the DMA runs past the table.
- DMA channels: 0 and 1 the line tables, 2 the backdrop (or the sub screen's 3D line), 3 the 3D list
  and every VRAM copy. Never call a libnds function that copies with DMA 3 without waiting
  (`oamUpdate`); the list's interrupt is lost and the game hangs.
- DMA from CPU-written memory needs `DC_FlushRange` first; `copyToVram` is the one way in. DMA can't
  read DTCM (the stack) or ITCM, so the CPU copies a local buffer. melonDS emulates neither.
- VRAM ignores 8-bit writes, and `memset` may use them: write 16 bits at a time (`clearVram`).
- The ARM7 writes main RAM behind the ARM9's cache (the microphone's buffer): invalidate before reading.
- Timers: 0 is Maxmod's stream, 1 and 2 the `platform::ticks` cascade, 3 dswifi's in link
  builds and during local wireless play, and the sampling profiler's in `PROFILE=1` replay ROMs.

## Gotchas

- Never libnds's sleep: `init` turns it off, and `os.cpp` sleeps the console only when the lid closes,
  between frames.
- In `DL_LINK` builds the VBlank wait is `debug_link::waitForVBlank`; `swiWaitForVBlank` halts the
  CPU and starves dswifi's thread. A panic keeps the link running so the next build still arrives.
- Local wireless play needs the same: it sets `platform::waitForVBlank` (`vblank_wait.h`) to a wait that
  yields. dswifi 0.4.2 can't be stopped and started again (in melonDS, `Wifi_DisableWifi` or
  `Wifi_Deinit` is final), so once used it stays on, idle between sessions, and keeps about 45 KB of heap.
- A `DL_CONSOLE_DSI` game panics on a DS before any constructor touches the DSi's extra RAM.
