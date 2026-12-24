# platform/pc

The PC host's half of the platform interface (`platform/platform.h`, `os.h`): an SDL3 window that
behaves like a DS. Walkthrough: docs/learning/pc-host.html. Only this folder includes SDL.

## Parts

- Files at the top: the platform itself. `platform.cpp` (window, events, frame timing, pause and lid
  keys), `audio.cpp` (Maxmod's headless player and the chip-sound mixer), `microphone.cpp`, `storage.cpp`,
  `os.cpp`, `panic.cpp`, `rom_files.cpp`, `dsi_link_stand_in`, `host_options.h` (the command line).
- `ds_display/`: the PC's model of the DS display hardware. `DisplayEmulator` (2D engines, compositing)
  owns the 3D `GeometryEngine` -> `PolygonList` -> `RenderingEngine` chain. SDL-free.
- `ds_sound/`: `PsgChannel`, the DS's tone and noise channels. SDL-free.
- `input_script/`: recordings (`--record`), written in the input-script format whose reader is
  `core/input/input_script.h` (shared with the DS's `build REPLAY=`). SDL-free (tested). `platform.cpp`
  plays a script (`--input`) in `pollInput`, captures in `present`.
- `local_link/`: `UdpLink`, local wireless between games on this PC, over UDP on 127.0.0.1 (C3a,
  docs/console-plan.md). SDL-free (tested).
- `crash_report/`: the crash handler of the PC host and the editor (`crash_handler.h`), and the report's
  text, built without the C library (`crash_report.h`, tested). SDL-free. Code in the handler may make
  system calls only: no heap, stdio or SDL.
- `main.cpp`: the program's entry point (the top layer, like `platform/nds/main.cpp`).

## Invariants

- `ds_display/`, `ds_sound/`, `input_script/`, `local_link/` and `crash_report/` stay SDL-free: the tests, the editor and (for `ds_sound/`) the converter
  compile them on their own (`tools/test.mk`, `editor.mk`, `duality.mk`). The rest of this folder is
  only in `build pc`.
- The platform never includes the layers above it. The PC's tooling (resource monitor, scene-file
  reloading, F2 shapes) lives in `duality/pc_tools/` and is called through `pc_tool_hooks.h`;
  `main.cpp` fills the hooks in (`pc_tools::install`). A new tool key or per-frame tool goes there.
- The models work in the hardware's fixed point; their tests (`tests/platform/`) include pixel
  comparisons with melonDS captures.
- `DisplayEmulator` keeps the same frame-safe VRAM books as the DS (`platform/frame_safe_allocator.h`,
  `platform/vram_write_queue.h`): `commitFrame` before `render`, and a write into blocks the shown frame
  uses is logged. The log catches, on the PC, a VRAM write path that skips the books, which on the DS
  shows as a torn or wrong frame.

## Gotchas

- `quit()` must unload the scene while the platform is still alive (the `quitting` hook does this).
- The DSi's system controls are stand-ins in `platform.cpp`: the Wi-Fi switch is a flag, and a restart
  into another program (`os::rebootInto`, System Settings) prints what the DSi would do and quits.
- A replay has nobody at the window: nothing in it may wait for a key or a message box (panics exit
  with code 2; `--paused` is refused).
