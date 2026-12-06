# Toolchain download from the editor

Goal: someone who has never set up DS homebrew unzips a release, opens the editor and presses Play.
The user's own paths come first; fetching the compilers is one option the editor offers, never the
default it falls into. One piece per session.

## Hygiene rules (the owner's condition)

- Everything goes in one folder beside the engine, `toolchain/` (next to `build/`, ignored by git).
  Removing that folder removes all of it.
- Nothing outside it: no PATH or registry changes, no Start Menu entries, no files in the home
  folder, no administrator rights. A toolchain the user installed (C:\msys64, /opt/wonderful) is used
  when present and never touched.
- Never silent: a dialog says what will be downloaded, roughly how large, and where, with Cancel. The
  editor's menu has Remove toolchain and Update toolchain.

## What is known (2026-12-06, from wonderful.asie.pl's getting-started pages)

- Wonderful supports Windows 10+ through MSYS2, Linux x86-64 and AArch64, and macOS 26+ on Apple
  Silicon only. Intel Macs and older macOS are not supported.
- Windows: Wonderful lives at `/opt/wonderful` inside an MSYS2 root ("other installation locations
  are not supported"). Bootstrap: `wf-bootstrap-windows-x86_64.tar.gz`, then `wf-pacman -Syu wf-tools`.
- Linux and macOS: `wf-installer.sh`. The page does not say where it installs or whether the folder
  can move.
- No sizes are published. BlocksDS's own setup page was unreachable, so whether it ships prebuilt
  binaries outside Wonderful is unchecked.

## Finding an existing install first

The download is the last resort. The editor checks, in order, and stops at the first that builds:

1. The paths set in Edit > Editor settings, Paths: BlocksDS's folder, the ARM GCC folder (Wonderful), and on
   Windows the MSYS2 folder. Each can be left empty to be found automatically.
2. The environment: `BLOCKSDS`, `WONDERFUL_TOOLCHAIN` (what duality.mk already reads).
3. The usual places: `/opt/wonderful`, `/opt/blocksds/core`; on Windows an MSYS2 at `C:\msys64` (or
   one found from its uninstall entry) with Wonderful inside it.
4. duality's own `toolchain/`.

"Found" means it works, not that a folder exists: ARM GCC runs and BlocksDS's libnds and ndstool are
there. A Wonderful install without BlocksDS gets an offer to add that one package to it (its own
`wf-pacman`, with consent) rather than a second copy. devkitPro's devkitARM doesn't count: its libnds
is a different library.

When nothing works, the editor says what is missing and offers two equal choices: "Set paths..."
(opens Edit > Editor settings, Paths) and "Download into duality's folder...". It never downloads on its own, and
the paths stay editable afterwards, so a missed install never forces a duplicate.

## Design (recommendations; owner to confirm)

- **D1, Windows.** A private MSYS2 in `toolchain/msys64` (the msys2-base archive), with Wonderful at
  its own `/opt/wonderful` and UCRT64's `make`, `gcc` and `sdl3`. That satisfies Wonderful's fixed path
  without touching C:\. `tools/build.cmd` uses `toolchain/msys64` when present, else `C:\msys64`.
- **D2, Linux and macOS.** Wonderful's bootstrap unpacked into `toolchain/wonderful`, if the spike
  shows it runs from there (WONDERFUL_TOOLCHAIN and BLOCKSDS are already variables in duality.mk). The
  PC host uses the system's compiler and SDL3; the editor names the one package command to run
  instead of installing system packages itself.
- **D3, size.** Two parts, fetched when first needed: the DS part (ARM GCC, BlocksDS) on the first
  build, the PC part (Windows only: UCRT64 gcc, SDL3) on the first Play on PC. Packages come from
  the projects' own servers, so duality redistributes no GPL binaries.
- **D4, versions.** Latest packages at download time, written to `toolchain/versions.txt` and shown
  in the editor; Update toolchain is explicit, never automatic.
- **D5, failure.** Download into `toolchain/.partial/` and rename when complete, so an interrupted
  download never leaves a half toolchain that looks usable.

## Pieces

1. **Spike (measure, no editor code).** On Windows: msys2-base unpacked into a test folder, Wonderful
   and BlocksDS installed inside it, a game built with it. Record download and installed sizes of
   each part. On Linux (CI container): does Wonderful's bootstrap run from a folder other than
   `/opt/wonderful`? On macOS 26 (CI): the same.
2. The detection: which toolchain the build would use, shown in the editor (Help > Toolchain), and a
   clear message instead of make's error when none is found. Also a warning when the engine or game
   path contains a space: make can't build there, and "C:\Users\First Last\Downloads" is a likely
   place to unzip a release.
3. The download dialog and installer for the platform the spike settles first (Windows).
4. Linux and macOS installers; Remove and Update; README "Getting started" shrinks to "unzip, open,
   press Play".

## Status

- The prerequisite is done: games' Makefiles take `DUALITY ?=` and the editor passes its
  own engine folder (`editor/project/builds/build_command.h`), so game folders can live anywhere.
- **Piece 1, Windows half done 2026-12-06.** A private MSYS2 in `toolchain/msys64` works, so D1
  holds. The showcase compiles for the DS and builds and links for the PC with it alone. Linux and macOS
  (CI) remain.

  | Part | Download | Installed |
  |---|---|---|
  | MSYS2 base (sfx) + first `pacman -Syu` | 43 + 7 MB | 260 MB |
  | PC: make, ucrt gcc, sdl3, pkgconf, diffutils | 79 MB | 490 MB |
  | Wonderful bootstrap + wf-tools | 9 MB | 15 MB |
  | DS: blocksds-toolchain (ARM GCC 16.2, BlocksDS) | 146 MB | 523 MB |
  | Total (package caches 242 MB of it; `pacman -Scc` frees them) | ~285 MB | 1.55 GB, 22,840 files |
  | Optional, dldoc only: ucrt clang (libclang) | 85 MB | ~580 MB |

  Times on this connection: first start 13 s, PC packages 42 s, DS packages 55 s.

  Findings the installer must follow:
  - Windows 10's `tar.exe` hangs on `.tar.xz` (no CPU, no output). Use `msys2-x86_64-latest.sfx.exe
    -y -o<dir>`; the Wonderful bootstrap is gzip and the private MSYS2's tar unpacks it.
  - Start the private bash with `HOME` unset and a PATH of only System32. Git Bash exports
    `HOME=C:\Users\...`, and that would put MSYS2's dotfiles in the real home. With that, the first start
    makes `/home/<user>` inside the folder and its keyring setup leaves no gpg-agent running.
  - `wf-pacman -Syu wf-tools` first upgrades wf-pacman alone and asks to be run again, so the
    installer runs it twice.
  - The PC build also needs `pkg-config` (`mingw-w64-ucrt-x86_64-pkgconf`) and `cmp` (`diffutils`).
  - Wonderful's pacman has `SigLevel = Optional`, so only HTTPS vouches for its packages.

  Problems for the plan (owner to decide):
  - The download gets BlocksDS 2.0.1, and the engine doesn't link with it (C:\msys64 has 1.25.0;
    ARM GCC is the same build). `platform/nds/exit_in_interrupt.cpp` reads libnds's
    `irq_nesting_level`, gone in 2.0. Its comment expected this (libnds moved FIFO messages to a
    thread). BlocksDS's server keeps only the latest package and Wonderful's dated snapshots stop in
    2024, so a version can't be pinned. D4 has to change. The engine follows the latest BlocksDS, and CI
    builds against it so a break shows before users hit it. Porting to 2.0 is a prerequisite of piece 3.
  - duality.mk's `HAS_LIBCLANG` counts an existing `dldoc.exe` as proof, so a dldoc built against
    another MSYS2 fails the build (missing DLLs, error 127) instead of skipping the docs. Piece 2
    should test that dldoc runs.
  - The spike's test build is in the scratchpad (showcase copy, `ENGINE_ROOT` overridden so the shared
    engine objects weren't mixed); `toolchain/` keeps the private MSYS2 for piece 3's testing.
