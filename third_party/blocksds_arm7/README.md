# BlocksDS ARM7 core (altered)

BlocksDS' default ARM7 program, by Michael Noland, Jason Rogers, Dave Murphy and Antonio Niño Díaz,
https://github.com/blocksds/sdk, **zlib licence** (`LICENSE`, the folder's `COPYING`).

- Version: tag `v2.0.1`, the BlocksDS installed here (`version.txt`).
- Source: `sys/arm7/main_core/source/main.c`
  (`https://raw.githubusercontent.com/blocksds/sdk/v2.0.1/sys/arm7/main_core/source/main.c`).
- Local changes (marked at the top of `main.c`): Maxmod always on, dswifi only with `USE_DSWIFI`,
  the libxm7 and `DEBUG_LIBS` branches removed, three added calls, `dlInstallDsiSystemFifo()` and, in
  the main loop, `dlPowerButtonFrame()` and (with `DL_LOCAL_PLAY`) `dlKeepRadioAwake()`.
- Used by: games with local wireless play (a `LocalSession` in a scene), and games built with
  `DSI_SYSTEM := 1` or `CONSOLE := DSi` (duality.mk), in place of BlocksDS' prebuilt
  `arm7_maxmod.elf` / `arm7_dswifi_maxmod.elf`. The added handler is
  `duality/platform/nds/arm7/dsi_system_arm7.c`: the DSi's Wi-Fi switch and the warm reset into
  System Settings, which the prebuilt program can't do, and the power button (a game saves before
  the reset). For wireless play, `radio_awake_arm7.c` keeps the radio from putting itself to sleep.
