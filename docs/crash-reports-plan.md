# Crash reports: a log file, a crash handler and symbols for the editor (plan, 2026-12-21)

A released editor is stripped of its debug info (docs/architecture.md, "Portable Linux builds"). When it
crashes on someone else's machine, they need something to send, and the owner needs a way to turn it into
source lines. Today the editor writes no file: its messages go to the Output panel and the terminal, and
a hard crash (an invalid memory access, or undefined behaviour without UBSan) closes the window with no
message. Engine panics are not the problem: their message and `file:line` are compiled in as text, and
the editor's preview catches them (`editor/canvas/preview/preview_platform.cpp`).

The method is the one large programs use (Firefox's and Chrome's crash reporters), scaled down: the
program records raw addresses when it crashes, the project keeps the unstripped build of every release,
and the owner maps the addresses to lines afterwards.

**One piece per session.** A session reads this file's *Status*, its own piece, and the files the piece
names. At the end it updates *Status* (one line: date, commit), records decisions in architecture.md, and
waits for the owner's approval to commit. Every piece follows CLAUDE.md's rules, including a test for new
logic and docs/writing-guide.md for the pages a person reads.

## Status

| Piece | State |
|---|---|
| R1 the editor's log file | done 2026-12-21 (branch r1-editor-log); decisions 1, 2 and 4 made as recommended |
| R2 the editor's crash handler | done 2026-12-21 (branch r2-crash-handler); decision 3 made as recommended; Windows and Linux (WSL test program) checked, the full editor on Linux by CI |
| R3 release symbols and a tool that reads a report | planned 2026-12-21; after R2 |

## Decisions for the owner

Each has a recommendation; a piece starts only when its decisions are made.

1. Where the files go. Recommended: inside duality's folder, `build/logs/` and `build/crash-reports/`.
   The full zip's rule is that duality writes nothing outside its folder (docs/toolchain-plan.md), and
   deleting the folder then removes everything. The system's place for such files
   (`~/.local/state/duality/` on Linux, `%LOCALAPPDATA%` on Windows) was rejected: it outlives the folder,
   and two copies of duality would share it.
2. How many logs to keep. Recommended: the current session's and the four before it (`editor.log`,
   `editor.1.log` to `editor.4.log`), moved along at each start. A crash often shows only when the
   editor is started again, so the session before the current one has to survive.
3. Whether reports are sent anywhere. Recommended: no. The editor shows where the report is and asks the
   user to attach it to a GitHub issue. Sending needs a server someone runs, and a report holds paths
   that can name the user.
4. How a report names its build. Recommended: editor.mk compiles in the duality version and commit
   (`git describe --always --dirty`, `unknown` outside a git checkout or a release), and the editor
   prints it in the log's first line and in the About box. Without it, a report can't be matched to the
   unstripped build that reads it.

## R1 The editor's log file

**Goal.** Everything the Output panel shows is also in a file that survives the editor closing.

**What exists.** `OutputLog::add` (`editor/output_log/output_log.cpp`) receives every line the Output
panel shows and echoes it to stdout or stderr.

**Design.**
- At start, before anything is logged, the editor moves the old logs along (decision 2) and opens
  `build/logs/editor.log` for appending. Its first line names the version and commit (decision 4), the
  system, and the time.
- `OutputLog::add` appends each line with its time and level, and flushes it, so a crash right after a
  line still leaves that line in the file.
- Help > Open logs folder opens `build/logs/` in the system's file manager.
- The file's name and rotation are plain C++ in `editor/output_log/`, tested in `tests/editor/` (rotation
  with zero, one and five old files; a folder that can't be written leaves the editor running, with a
  warning in the Output panel).

## R2 The editor's crash handler

**Goal.** A hard crash leaves a report file, and the next start of the editor points to it.

**Design.**
- At start the editor installs handlers for crashes: `sigaction` for SIGSEGV, SIGILL, SIGFPE, SIGBUS and
  SIGABRT on Linux and macOS (on a separate stack, `sigaltstack`, so a stack overflow is caught too), and
  `SetUnhandledExceptionFilter` on Windows.
- A handler may call only functions that are safe in that state, so it writes with `write()` to a file
  it opened at start: `build/crash-reports/editor-DATE-TIME.txt` gets the signal or exception, the raw
  return addresses (`backtrace()` on Linux and macOS, `CaptureStackBackTrace` on Windows), the address the
  program was loaded at (needed because addresses move each run), and the version and commit. Then the
  program ends.
- The next start finds a report newer than the last one shown and offers, once, to open its folder, with
  the GitHub issues address. Showing a dialog from the handler itself was rejected: the program's state
  is unknown at that point, and SDL may be what crashed.
- The PC host's existing handler (`duality/platform/pc/panic.cpp`) gets the same addresses, so a game
  developer's crash report has them too. Its message box stays.
- Test: a hidden command-line option (`--crash-test`) dereferences a null pointer. A test script runs
  it and checks that the report exists, names SIGSEGV and has at least one address. The real check is
  by hand: a crash on Linux and one on Windows, with the report read by R3's tool.

## R3 Release symbols and a tool that reads a report

**Goal.** The owner turns a report from a released editor into source lines.

**Design.**
- CI uploads each system's unstripped release editor as an artifact named for the version, and the
  release workflow attaches them to the draft GitHub release (about 75 MB compressed for Linux, so not
  in the zips users download).
- `tools/crash_lines.sh REPORT EDITOR` subtracts the load address from each return address and runs
  `addr2line -f -C -e EDITOR` on the results, printing function, file and line per frame. MinGW's GCC puts
  DWARF debug info into the `.exe` as on Linux, so the same tool reads Windows reports (with the MSYS2
  `addr2line`). macOS needs `atos` instead; the script picks by the report's system.
- Test: R2's `--crash-test` run on a release build, its report read with the unstripped copy, names the
  test option's function.

The pieces don't cover a crash in a game on the DS. There, a panic already shows its message on the
DS's crash screen (duality/platform/nds/panic.cpp).
