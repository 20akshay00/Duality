# Toolchain packaged with the editor

Goal: someone who has never set up DS homebrew unzips a release, opens the editor and presses Play,
also years from now with nobody maintaining duality. Each release therefore comes in two zips per
platform, and the larger one carries the toolchain the release was tested with. One piece per session.

| Zip | Contents | For |
|---|---|---|
| `duality-<version>-<os>.zip` | the editor and the engine | people with their own toolchain |
| `duality-<version>-<os>-full.zip` | the same plus `toolchain/` | everyone else; works offline |

## Hygiene rules (the owner's condition)

- The toolchain lives in one folder beside the engine, `toolchain/` (next to `build/`, ignored by
  git). Removing that folder removes all of it.
- Nothing outside it: no PATH or registry changes, no Start Menu entries, no files in the home
  folder, no administrator rights. A toolchain the user installed (C:\msys64, /opt/wonderful) is used
  when present and never touched.
- Nothing is downloaded. The editor's menu has Remove toolchain and Reinstall toolchain.

## What is known (2026-12-06, from wonderful.asie.pl's getting-started pages)

- Wonderful supports Windows 10+ through MSYS2, Linux x86-64 and AArch64, and macOS 26+ on Apple
  Silicon only. Intel Macs and older macOS are not supported.
- Windows: Wonderful lives at `/opt/wonderful` inside an MSYS2 root ("other installation locations
  are not supported"). Bootstrap: `wf-bootstrap-windows-x86_64.tar.gz`, then `wf-pacman -Syu wf-tools`.
- Linux and macOS: `wf-installer.sh` installs to `/opt/wonderful` and edits shell profiles, so
  duality uses the bootstrap archive instead (piece 1).
- BlocksDS's package server keeps only its latest package, and Wonderful's dated snapshots stop in
  2024, so upstream versions can't be pinned.

## Finding an existing install first

The editor checks, in order, and stops at the first that builds:

1. The paths set in Edit > Editor settings, Paths: BlocksDS's folder, the ARM GCC folder (Wonderful), and on
   Windows the MSYS2 folder. Each can be left empty to be found automatically.
2. The environment: `BLOCKSDS`, `WONDERFUL_TOOLCHAIN` (what duality.mk already reads).
3. The usual places: `/opt/wonderful`, `/opt/blocksds/core`; on Windows an MSYS2 at `C:\msys64` (or
   one found from its uninstall entry) with Wonderful inside it.
4. duality's own `toolchain/` (the full zip).

"Found" means it works, not that a folder exists: ARM GCC runs and BlocksDS's libnds and ndstool are
there. devkitPro's devkitARM doesn't count: its libnds is a different library. A toolchain the user
installed has whatever BlocksDS version it has; the editor reads BlocksDS's `version.txt` and warns
when it differs from the one in `toolchain/toolchain.lock`.

When nothing works, the editor says what is missing and offers "Set paths..." (opens Edit > Editor
settings, Paths), and names the full zip as the other way.

## Design (owner's decisions, 2026-12-06)

- **D1, Windows.** A private MSYS2 in `toolchain/msys64` with Wonderful at its own `/opt/wonderful`
  and UCRT64's `make`, `gcc`, `sdl3`, `pkgconf` and `diffutils`. CI installs it and the zip carries it
  installed. MSYS2 holds no absolute paths, so it runs wherever it is unzipped (piece 3 confirms
  this). `tools/build.cmd` uses `toolchain/msys64` when present, else `C:\msys64`.
- **D2, Linux and macOS.** The zip carries Wonderful's bootstrap and the package files, not an
  installed tree, because installed binaries hold absolute paths (piece 1). The first build installs
  them offline into `toolchain/wonderful` with `wf-pacman -U`, which writes the real folder into the
  Linux binaries; on macOS the same step then rewrites the paths and signs the files again (piece 1's
  step A2). The PC host uses the system's compiler and SDL3; the editor names the one package command
  to run instead of installing system packages itself.
- **D3, versions.** A release keeps the toolchain it was tested with forever. `toolchain/toolchain.lock`
  lists each package's name, version and SHA-256. Reinstall toolchain repeats D2's first-run step
  from the files in the zip (it repairs an install and one whose folder moved); there is no Update.
  Moving to a newer toolchain is maintainer work. The maintainer ports the engine, and the release
  workflow picks up what upstream serves that day. Nothing is scheduled.
- **D4, licence.** The full zips make duality a distributor of GPL binaries (GCC, binutils), so each
  release also holds their source archives (GPLv3 section 6). Piece 3 works out where each package's
  source comes from.
- **D5, sizes.** From piece 1: Windows' toolchain is 1.3 GB installed (without package caches),
  probably 400-500 MB zipped; Linux's and macOS's package files are about 150 MB. GitHub allows 2 GB
  per release file.
- **D6, nothing the user doesn't need (owner's rule).** Before zipping, CI deletes from the toolchain
  what no build uses, then builds the showcase for the DS and the PC from the stripped tree; a cut
  stays only if both builds pass. Measured in the Windows tree (1.55 GB):

  | Cut | Size |
  |---|---|
  | Package caches (`var/cache/pacman`, `opt/wonderful/pacman/cache`) | 242 MB |
  | Translations (`share/locale`) | 83 MB |
  | Manuals and docs (`share/man`, `share/doc`, GCC's `share/`) | ~38 MB |
  | GCC libraries for CPUs a DS lacks (`mpcore`, `thumb/mpcore`, `thumb/armv6-m`) | ~80-110 MB |
  | `cc1obj.exe` (the Objective-C compiler) | 33 MB |

  That leaves about 1.05 GB. `lto1.exe` (31 MB) goes only if no build uses link-time optimisation.
  The PC compiler's headers and libraries (`ucrt64/include` and `ucrt64/lib`, about 420 MB) stay,
  because Play on PC needs them and thinning them is fiddly. On Linux and macOS the first-run install
  makes the same cuts after `wf-pacman -U`.
- **D7, what still drifts.** On Linux and macOS the PC host uses the system's compiler (SDL3 is built
  from `third_party/sdl3` on Linux since 2026-12-21), and a future OS version can change the rules
  (macOS code signing, for example). The zips depend on GitHub keeping the repository's releases.
- **D8, inklecate (2026-12-21).** Every full zip carries ink's compiler in `toolchain/inklecate`,
  inkle's release v1.1.1 for its system with ink's licence, put there by `tools/toolchain/inklecate.sh`
  (pinned by SHA-256; a line in `toolchain.lock`). It is a .NET program of about 60 MB, x86-64 only,
  so Apple Silicon Macs run it through Rosetta. duality runs it with
  `DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1`, which needs no ICU library and gives identical output for
  the showcase's English and French stories. The slim zips leave it out like the rest of `toolchain/`.

## Pieces

1. **Spike (measure, no editor code).** Done; results in Status.
2. The detection: which toolchain the build would use, shown in the editor (Edit > Editor settings, Paths), and a
   clear message instead of make's error when none is found. Also a warning when the engine or game
   path contains a space: make can't build there, and "C:\Users\First Last\Downloads" is a likely
   place to unzip a release.
3. The release workflow builds the full zips: the toolchain installed from upstream on the day,
   `toolchain.lock`, and the GPL source archives, with D6's cuts. It confirms the Windows toolchain builds the
   showcase after unzipping into a second folder. Needs the engine ported to BlocksDS 2.0 first.
4. The first-run install on Linux and macOS (D2); Remove and Reinstall; README "Getting started"
   shrinks to "unzip, open, press Play".

## Status

- The prerequisite is done: games' Makefiles take `DUALITY ?=` and the editor passes its
  own engine folder (`editor/project/builds/build_command.h`), so game folders can live anywhere.
- **Piece 1 done 2026-12-06.** On Windows a private MSYS2 in `toolchain/msys64` works, so D1
  holds. The showcase compiles for the DS and builds and links for the PC with it alone. On Linux and
  macOS (CI, branch `spike/toolchain-relocate`) a Wonderful install in a project folder builds a
  minimal libnds ROM, so D2 holds. The Linux and macOS results follow the Windows ones below.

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
    2024, so a version can't be pinned upstream. D3 now ships each release's tested toolchain in its full zip.
    Porting to 2.0 is a prerequisite of piece 3. Ported 2026-12-06: the exit wrap (`--wrap=exit` and
    its source file) is removed, since libnds 2.0.1's `fifosystem.c` has a FIFO thread; every example
    and course chapter builds against 2.0.1. Quitting to a loader is not yet tried. The owner's C:\msys64
    is on 2.0.1 too.
  - duality.mk's `HAS_LIBCLANG` counts an existing `dldoc.exe` as proof, so a dldoc built against
    another MSYS2 fails the build (missing DLLs, error 127) instead of skipping the docs. Piece 2
    should test that dldoc runs.
  - The spike's test build is in the scratchpad (showcase copy, `ENGINE_ROOT` overridden so the shared
    engine objects weren't mixed); `toolchain/` keeps the private MSYS2 for piece 3's testing.

  Linux (Ubuntu runner) and macOS 26 (Apple Silicon runner), Wonderful in a folder beside the checkout:

  | | Linux x86-64 | macOS arm64 |
  |---|---|---|
  | blocksds-toolchain download | 152 MB | 138 MB |
  | Installed, with bootstrap and wf-tools | 733 MB | 744 MB |
  | `wf-pacman` from the folder | works | works |
  | Minimal libnds ROM | builds | builds after the rewrite below |

  - `wf-pacman` finds its root from its own location. The `wf-config` script does not, because its first
    line names `/opt/wonderful/bin/wf-lua`. The installer writes `etc/pacman.d/10-blocksds.conf` (a
    `[blocksds]` section with the `rolling/<platform>/$arch/` server) instead of running it.
  - On Linux `wf-pacman` rewrites each installed binary's loader and RUNPATH to the folder it installs
    into (`readelf` shows `<folder>/lib/ld-musl-x86_64.so.1`). The paths are absolute, so moving
    duality's folder breaks the toolchain. Piece 2's detection runs ARM GCC, which catches that, and
    offers a reinstall.
  - On macOS `wf-pacman` leaves `/opt/wonderful/lib/...` in the binaries, and `cc1` fails to load
    `libzstd.1.dylib`. After every install or update the installer rewrites those paths with
    `install_name_tool -change` (30 files) and signs each changed file again with `codesign -f -s -`,
    because arm64 macOS refuses unsigned code. It also rewrites the `#!/opt/wonderful` line of the
    nine `wf-*` scripts. The spike's step A2 is the reference.
  - Unpacking the package files directly, without `wf-pacman`, gives Linux binaries that still name
    `/opt/wonderful` as their loader, so that route needs the same rewrite plus `patchelf`. It has no
    advantage over running `wf-pacman`.
  - Delete the branch `spike/toolchain-relocate` once piece 3's release workflow builds the full zips.
- **Piece 2 done 2026-12-06.** `editor/project/builds/toolchain_finder.h` tries the four places in
  order (tested with a fake probe); `toolchain_here.cpp` looks on the real machine, MSYS2's uninstall
  entries included. Builds get the result in their environment (`DL_MSYS2`, `WONDERFUL_TOOLCHAIN`,
  `BLOCKSDS`; no `HOME` for the bundled MSYS2). Edit > Editor settings, Paths has a Toolchain section:
  the folders, the choice and why earlier places failed, and Check again; Play and Export stop with the message
  when nothing works and warn about a space in a folder. duality.mk counts dldoc only if it runs. Built
  the showcase's registry through `build.cmd` with both C:\msys64 and `toolchain/msys64`.
  - Changed from D1: from the command line, `build.cmd` prefers C:\msys64 (when Wonderful is in it)
    to `toolchain/msys64`, the editor's order, so both build with the same toolchain.
  - Left for piece 3: the warning when BlocksDS's `version.txt` differs from `toolchain.lock`, since the
    lock's format is made there.
  - Not yet seen in the GUI: the settings section.
- **Piece 3 built 2026-12-06; not yet released.** `tools/toolchain/` installs the toolchain (Windows: a
  private MSYS2 with Wonderful; Linux and macOS: Wonderful's bootstrap and package files), writes
  `toolchain.lock` and makes D6's cuts. The workflow builds the full zips for tags, by hand and on
  `full-zip/*` branches. The editor warns when BlocksDS differs from the lock's version. Run 47645900101
  (branch `full-zip/toolchain`, `f1b7cd2`) passed every job. On Windows the showcase built for the DS
  and the PC from a second unzipped copy. Full zips: Windows 399 MB, Linux 208 MB, macOS 151 MB.
  - Left: the GPL source archives (D4). Until they exist, the full zips stay out of the release.
    Where each source comes from (checked 2026-12-06):
    - MSYS2 (Windows zip only): 62 of its 108 packages are GPL or LGPL. Every one has a signed
      archive at `repo.msys2.org/{msys,mingw}/sources/<base>-<version>.src.tar.zst`, named by the
      package base, not the package name. Together 698 MB. Largest: msys2-runtime 122 MB, gcc and
      mingw-w64-gcc 102 MB each, libargp 82 MB. The server keeps old versions (gcc's go back to 14.2).
    - Wonderful (all three zips): no source archives. Recipes are in Codeberg's
      `WonderfulToolchain/wonderful-packages` (`packages/<name>/PKGBUILD`, `packages/templates/`).
      GCC is its fork `WonderfulToolchain/gcc` at the commit in the version (`be93d9d35bf`), plus gmp,
      mpfr, mpc and isl tarballs. Codeberg's archive download of that commit times out (504), so CI
      fetches the commit with git and runs `git archive`. binutils is GNU's `binutils-2.47.tar.xz`
      plus one patch from `wonderful-packages`. Recipes move on `main`, so CI takes the recipe commit
      of the build day and checks each recipe's version against the lock.
    - BlocksDS: the libraries are zlib, MIT and CC0, but ndstool (GPLv3), grit (GPLv2) and dlditool
      are GPL, and the install has no source for them. Source: Codeberg `blocksds/sdk` tag `v2.0.1`
      with its submodules (the tools are submodules). `version.txt` reads `v2.0.1-dirty`, so the
      package was built with local changes that the tag lacks.
    - Wonderful builds each system's packages at different times, so versions differ between the
      locks: binutils is `2.47-2` on Windows and `2.47-1` on Linux and macOS; wf-pacman `7.1.0-3` and
      `-5`; the wf-lua packages are at different commits. The recipes on `main` match only some of
      them. Linux adds GPL packages that the others lack: `runtime-gcc-libs 0.3.24` and `wf-patchelf`.
      On Windows `runtime-gcc-libs` only copies MSYS2's UCRT64 DLLs, so MSYS2's gcc source covers it.

    The owner's decisions (2026-12-06): two release files, `sources-msys2` and `sources-wonderful`
    (with BlocksDS); CI rebuilds ndstool, grit and dlditool from the `v2.0.1` tag and replaces
    BlocksDS's binaries with them, so the source shipped is exact. The Windows zip's package list is
    not trimmed for now.

    The work, in order:
    1. `windows.sh` and `unix.sh` also write `toolchain/SOURCES.txt`: each GPL or LGPL package, its
       version and the release file that holds its source. MSYS2 lines need the package base, which
       is in `/var/lib/pacman/local/*/desc` (`%BASE%`), not in `pacman -Q`.
    2. `tools/toolchain/sources.sh` (a Linux job after the three full-zip jobs, reading their
       SOURCES.txt): fetches the MSYS2 archives; clones `wonderful-packages` with full history and, for
       each GPL package of each system, finds the recipe commit whose version matches the lock and
       packs that commit's recipe folder and `templates/`; fetches each recipe's `source=` entries
       (`git+` entries by the commit in the version, with `git archive`); packs `blocksds/sdk` `v2.0.1`
       with its submodules. A version it can't match fails the job.
    3. Rebuild the three BlocksDS tools in each full-zip job. Linux's must run on older distributions,
       so it is built statically or in an old container; Wonderful's own builds use musl.
    4. The `release` job attaches the full zips and the two source files.
    Progress: 1, 2 and 4 are done (the `sources` job). 3 is written, 2026-12-09, but not yet run in CI:
    `tools/toolchain/blocksds_tools.sh` fetches the tag (only the tools' submodules), builds the three
    tools (static on Windows and Linux) and, for Linux and macOS, `repack`s them into the
    blocksds-toolchain package file with `repack_package.py` (which updates the package's `.MTREE`), then
    rewrites the package's hash in `toolchain.lock`. Windows replaces the installed files. Both add a
    `# ... rebuilt from blocksds/sdk TAG` line to the lock. Checked on Windows: the rebuilt tools need no
    DLLs; ndstool and dlditool give byte-identical ROMs to BlocksDS's builds, grit identical data (its
    header comment names the version); wf-pacman installs the repacked package and `-Qkk` finds no
    altered file. Run 48376549678 (2026-12-09): all three built on Linux (static) and macOS, and
    wf-pacman installed the repacked package on both. Its hooks rewrite the package's other binaries
    after install (Linux: loader paths, static ones skipped; macOS: signatures, every binary), so
    `-Qkk` always reports altered files; the job runs the three tools instead. Upstream BlocksDS is
    now 2.0.2; that run's Windows full zip built the showcase with it. **Run 48419383421 (`d394b1e`,
    2026-12-10) passed every job, sources included**: full zips Windows 401 MB, Linux 210 MB, macOS
    151 MB; the two source files together 932 MB. So D4's work is done; the first tag will be the
    first release with full zips (the `release` job runs only for tags, so it is still untried).
  - `wf-config` no longer knows the repository name `blocks`, so both installers write
    `etc/pacman.d/10-blocksds.conf` themselves, as the spike did.
- **Piece 4 built 2026-12-10; Linux and macOS not yet run.** `tools/toolchain/install.sh` checks each
  file in `toolchain/packages` against the lock, installs them offline into `toolchain/wonderful`
  (`wf-pacman -U`), makes D6's cuts and on macOS does step A2's rewrite. The editor runs it on a start
  where the bundled toolchain is needed and `toolchain/wonderful` doesn't exist yet (the finder's
  `bundledInstallable` and `bundledInstalled`); a broken install isn't retried at every start, and the
  message names Reinstall. Edit menu: Reinstall toolchain (Linux, macOS) and Remove toolchain, which
  deletes all of `toolchain/` after asking, on every system (the hygiene rule; only the full zip brings it
  back). README's Getting started leads with the full zip. CI unzips the Linux and macOS full zips
  elsewhere, installs, builds the showcase for the DS with the system's compiler (Ubuntu's, not the Arch
  container's) and lists anything written in the home folder.
  - Run 48432590509 (`15ab96d`, 2026-12-10) passed every job: Linux installs 21 packages (423 MB),
    macOS 18 (435 MB, 29 files rewritten); both built the showcase for the DS, Linux with Ubuntu's
    own compiler; nothing written in the home folder but the runner's logs. pacman printed "command
    failed to execute correctly": wf-tools-lua's install script, `wf-config migrate`, whose first line
    names /opt/wonderful. It acts only on BlocksDS's old thirdparty packages, so install.sh now passes
    `--noscriptlet` (not yet run in CI).
  - Not seen in the GUI: the two menu items and Remove's question.
  - BlocksDS 2.1.0 (2026-12-28): the engine needs it now, and the `linux` job's cache key says so (not yet run
    in CI). dswifi 2.0.1 ran lwIP's timers from its own thread, which may interrupt the game's, without lwIP's
    lock: a debug build that logged a lot crashed within seconds (`hardware_probes/camera_turn`). libnds now has
    timers 2 and 3, so `platform::ticks` reads its counter (2 us steps), and the sampling profiler has timer 1.
