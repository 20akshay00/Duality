# Working with coding agents (plan, 2026-12-27)

Many people now write games by directing a coding agent. This plan makes duality usable that way, for any
agent, and keeps it optional: a person who never uses one sees at most a few extra text files.

There are two audiences, and their notes must not mix:

- **Games**: an agent working in a game's folder, with a released duality somewhere else on the disk.
- **The engine**: an agent changing duality itself, in this repository.

A session reads *Status*, *Decisions* and its own piece, and updates *Status* at the end.

## Status

| Piece | State |
|---|---|
| A1 engine notes for any agent | merged 2026-12-27; the owner's rules are in `dsbrew/CLAUDE.md` |
| A2 notes in new games, and `run replay` | merged 2026-12-27; the guide (site/guides/coding-agents.md) and the tutorials' notes written 2026-12-28 |
| A3 trial with a fresh agent | run 2026-12-27, findings below; its fixes are merged |
| A4 a `check` command | outline; A3 showed little need |
| A5 stepping a running game | merged 2026-12-28 |
| A6 art recipes | outline; not needed for 2D in A3, 3D not tried |

## Decisions

Agreed 2026-12-27: notes are written for any agent, in `AGENTS.md` (https://agents.md), and games and the
engine get separate notes. No chat panel in the editor, and no MCP server for now: commands and files work
with every agent, and a server could wrap A5 later.

Decided 2026-12-27:

1. **How Claude Code finds the notes.** It reads `AGENTS.md` by itself only when no `CLAUDE.md` exists in
   the working folder or above it, and older versions don't read it at all. So beside each `AGENTS.md` is a
   `CLAUDE.md` holding the one line `@AGENTS.md`. Symlinks were rejected because Git on Windows checks them
   out as plain text files unless it is set up for them.
2. **New games don't get the notes by default.** The New game dialog has a tick for them, off until the
   person turns it on.
3. **The owner's own rules go in `dsbrew/CLAUDE.md`**, one folder above the repository. Claude Code reads
   it for every worktree, and it is in no repository.

## A1: engine notes for any agent

The repository has 15 `CLAUDE.md` files. A search for the owner, Claude, and machine paths found them in
two: the root's and examples/hedge_wizard's. The other 13 need only the rename.

1. Rename every `CLAUDE.md` to `AGENTS.md` with `git mv`, and add the one-line `CLAUDE.md` files.
2. Sort the root notes' lines by whom they are for:

| In the root notes now | Goes to |
|---|---|
| Layers, map, rules, commands, tests, navigation | stays |
| "The owner wants to understand the hardware", explaining concepts, small steps | `dsbrew/CLAUDE.md` |
| Commit only with the owner's approval, the `Co-Authored-By` line | `dsbrew/CLAUDE.md` |
| The owner runs the emulators and a DSi; no focus stealing | `dsbrew/CLAUDE.md`; what stays: never claim a result on hardware that nobody has seen |
| Work in a worktree, because the games build against this folder | `dsbrew/CLAUDE.md` |
| `..\emulators\`, `C:\MinGW64` | `dsbrew/CLAUDE.md`; the `MELONDS` and `DESMUME` variables stay |
| "Never build from Claude's Bash tool: it has no TMP" | stays, reworded: GCC fails in a shell without `TMP` |

3. In examples/hedge_wizard's notes, replace "the owner" with the person, and the Blender path with "Blender 4.4".
4. `tools/check_notes.py` looks for files named `CLAUDE.md`: change it to `AGENTS.md`, and make it fail on
   a `CLAUDE.md` that holds anything but the import, so the two can't drift apart.
5. Update the live mentions (`tools/check_layers.py`, `tools/test.sh`, `site/internals/testing.md`,
   `site/guides/baked-3d-art.md`, `configuration_warnings.h`, the lantern courtyard's files, open plans).
   Archived pages and the phase log keep the old name.

Done when the tests' note check passes and a search for "the owner" or "Claude" in any `AGENTS.md` finds
nothing. `launcher/` and `familiar/` are private and can follow whenever they are next worked on.

## A2: notes in new games, and `run replay`

1. With its tick on (off by default), New game copies tools/new_game/game_agents.md into the game as `AGENTS.md`, with the one-line
   `CLAUDE.md`, the way it copies icon.bmp. The file has another name in the engine so that no agent takes
   it for notes about the engine. Extend `tests/editor/project/test_new_game.cpp`.
2. `run replay ARGS` builds for the PC and runs the replay in the foreground, passing its arguments and
   exit code on. Today `run pc` takes only a scene name and starts the game detached. Started directly, the
   program exits with code 127 and no message unless the toolchain's DLLs are on the PATH, and `run pc`
   names `C:\msys64` even when the build used the toolchain from the full zip. Fix both here.
3. `--capture` with a frame the replay never reaches fails with a message. Today `--frames 120 --capture
   120` saves nothing and exits with 0, because frames count from 0.
4. The release zips carry the class reference in a plain form (`tools/plain_reference.py`, `reference/`): an
   index with a line per type, and a file per type about 40% shorter than its header. The site's own pages
   are no shorter than the headers. The Windows job makes it, and the release job adds it to every zip. The
   zips' `AGENTS.md` is a short one for people making games (tools/new_game/release_agents.md).
5. `duality-editor --new-game FOLDER TITLE [--agent-notes]` makes the same game with no window, so an agent
   can start one by itself. The root notes tell an agent that opens the engine's folder to use it.
6. A short guide on the docs site: what the files are, how to add them to an older game, and what to ask
   for. The existing games in tutorials/ get the notes too.

## A3: trial with a fresh agent

A fresh agent gets an unpacked release zip, a new game from A2, and one request for a small game. It must
not see this repository or `dsbrew/`, whose notes would be loaded from the parent folder, so the trial
runs in a folder elsewhere. Record every place it guessed wrong, searched long, or gave up. The findings
go here and decide what A4 to A6 contain. One run is enough to start. A second with another company's
agent would test the claim that the notes suit any agent.

### Findings (one run, 2026-12-27, Claude)

The request was a boat that catches things floating down, with a score, lives, sounds, a game-over screen and
rising difficulty. The agent had a finished game after 45 minutes. It made the game with `--new-game` at once,
and its scripts and scenes built at the first try. The replay ROM ran in melonDS with no frames dropped in its
worst second and the console busy about 9% of the time. Nobody has run it on a DS.

What went wrong, all fixed since:

- The editor didn't start on a PC without MSYS2 on its PATH: MSYS2's SDL3.dll needs libiconv-2.dll, which
  wasn't copied beside the editor or a game's PC build. Released Windows zips packed this way have the same fault.
- `run replay --capture "60,120"` called through `cmd /c` lost its comma.
- A build from Git Bash with `MSYS2_ARG_CONV_EXCL` set, as agents do to call `cmd /c`, couldn't find the
  engine's headers.
- Replays wrote to the player's own save file, so a replay depended on the one before. `run replay` now
  starts from an empty save folder.

What it did without:

- The generated class reference. It read the headers, shelf_life and a few site pages: 171,000 characters
  before it wrote anything, 25,000 of them the engine's own notes and README. The owner asked for less
  reading and less reinventing, which led to A2's item 4 and the notes' "Use what is there".
- Help with 2D art. It drew the art with a Python script and checked it by eye.

What cost it the most: testing the difficulty. It added logging to the game, predicted where things would
float in a script of its own, wrote replays from that and took the logging out again. That was about half of
the 45 minutes, and it is what A5 would replace.

Left as they are: `--print` on a missing node says so but exits with 0, and the agent passed over the log's
"screen blanked for a frame" at each scene change without telling the person.

## Later pieces, in outline

- **A4, `check`**: one command that builds for the PC, reports every scene error, runs a few frames of each
  scene that can start alone, saves a picture, and exits with a code. Useful to people and to CI too.
- **A5, stepping a running game**: `run step` and `--step` (`duality/pc_tools/step_session.h`; described in
  site/internals/pc-host.md, "Stepping", with its decision). A 40-line bot played A3's game through it, its
  source untouched: 50 seconds of play in 11.
- **A6, art recipes**: a general starting point drawn from examples/hedge_wizard's Blender kit, the 2D scripts in
  tutorials/shelf_life, and docs/baked-3d-art.md. The largest piece.
