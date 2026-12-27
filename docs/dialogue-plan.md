# Dialogue (plan, 2026-12-13)

Conversations for duality games: lines, speakers, choices, and story state that remembers what happened.
The engine supplies the logic and the drawing parts. A game supplies the look.

**One piece per session.** A session reads *Status*, *Decisions* and its own piece. At the end it updates
*Status* (one line: date, commit), records decisions on its subsystem's internals page (site/internals/), and waits for the owner's
approval to commit. Every piece follows AGENTS.md's engine rules.

## Status

| Piece | State |
|---|---|
| D0 ink feasibility | done 2026-12-13: measured in melonDS and on the DSi, `.ink` → inklecate → inkcpp → play checked on the PC; owner chose ink |
| D1 vendor inkcpp, `.ink` build step | done 2026-12-13: `third_party/inkcpp/` (3 bugs fixed, strings in a fixed block, `DL_INK_*` limits), `tools/dlstory`, `dialogue/*.ink` → NitroFS, tests; open: one story grows without limit (D1 findings) |
| D2 text primitives | split 2026-12-17. D2a text done 2026-12-17 (9baff98): `RichTextLabel` (wrap, markup baked on the PC, reveal), `DL_MARKUP_COLORS`, Label moved to `nodes/2d/text/`. D2b done 2026-12-18 (branch dialogue-d2, merged into main): `NinePatchRect` (import setting `ninePatch`), `ScreenAnchor2D`, `Camera3D::unprojectPosition`; showcase scene `talk` |
| D3 DialogueRunner node | done 2026-12-18 (branch dialogue-d3, merged into main before D5 at the owner's word): `DialogueRunner`, `duality/story/`, inkcpp `getline_alloc_steps` and `snapshot_into`, `@story` picker, monitor rows; showcase `talk` plays `dialogue/talk.ink` |
| D4 view templates | done 2026-12-19 (branch dialogue-d4, merged into main, e9a986d): `templates/dialogue/` (DialogueBox, SpeechBubble), Project > Add dialogue view, `RichTextLabel::textSize`, `DialogueRunner::playing`; showcase `talk` + `talk_box` |
| D5 editor: ink tab and play-through panel | done 2026-12-18 (branch dialogue-d5, merged into main): the Story panel (FileSystem: double-click a story): text edited in place (vendored ImGuiColorTextEdit), play-through on the engine's `LoadedStory`, step back, variables, knots, ink limits |

## Shape

Three layers. The rule that keeps the look open: **the runner never draws, and views never parse scripts.**

1. **Text primitives** (engine, no style attached): a character-by-character reveal on `Label`, line
   layout computed once before the reveal starts (so a word never jumps to the next line mid-word),
   inline markup baked PC-side into a list of commands, a 9-slice frame node (a 3×3-cut panel texture:
   corners fixed, edges and centre stretch), and anchoring a 2D element to a 2D or 3D node's screen
   position.
2. **DialogueRunner** (engine): plays a story asset. It emits signals (`lineShown`, `choicesOffered`,
   `ended`, plus a game-defined event for each tag) and waits for `advance()` or `choose(i)`.
3. **Views** (template scenes the user copies): a bottom box (frame, portrait, name, revealing label),
   which fits the DS's bottom screen, and a speech bubble anchored to its speaker, which works over 3D.
   Several views can listen to one runner.

## The script language

Most engines have no built-in dialogue language. Godot, Unity and Unreal leave it to add-ons: ink,
Yarn Spinner, Dialogic, Articy. The exceptions are engines built for story games: Ren'Py is its own
script language, and RPG Maker uses event commands. The common choice for a general engine is to adopt
an existing language, not invent one.

ink is inkle's language (80 Days, Heaven's Vault), MIT-licensed. A writer edits plain text: lines, `*`
choices, `->` jumps between named sections ("knots"), variables, conditions, and `#tags` on a line that
the game reads as data (speaker, portrait, music). Inky is its free editor, with a live play-through.
Example: `hardware_probes/ink/familiar.ink`.

The pipeline: `.ink` → **inklecate** (inkle's compiler, a self-contained .NET program for Windows,
macOS and Linux) → `.json` → **inkcpp's compiler** → `.bin`, which inkcpp's runtime plays on the DS.

## D0 findings (2026-12-13, inkcpp `a9251cf`)

Measured from the probe's builds (`hardware_probes/ink/README.md`):

- **It builds for the ARM9** with inkcpp's own switches (no exceptions, no RTTI, no iostream). Local
  fixes: a missing `#include <time.h>`, and two reads that assumed unaligned 32-bit loads work. They
  work on the PC, but on the ARM9 they return a rotated word, so the first ROM quit at once. The fix
  reads those values with `memcpy` (+3 KB). D1 should offer it upstream.
- **Code: +118 KB** of ARM9 code and constants against the same program without ink (472,148 vs
  353,580 bytes of text). 72 KB of it is `ink::` functions. The rest is library code it pulls in,
  including software floating point (the ARM9 has no FPU; ink numbers can be floats).
- **Story data: about 2.1× the raw text.** 2,000 generated lines (149 KB of text, tags and choice
  text) compile to 320 KB. This is roughly 160 bytes per line, held in main RAM if linked into the ROM.
  A real game would load each chapter from NitroFS instead.
- **Time**, playing all 2,000 lines plus 250 choices (DSi; melonDS in brackets, about 1.5× faster
  because it doesn't emulate the cache):

  | | mean | worst | of a 16.7 ms frame (worst) |
  |---|---|---|---|
  | load the story | 2.2 ms (1.3) | | |
  | `getline` (one line of text) | 0.84 ms (0.57) | 3.6 ms (2.1) | 22% |
  | `choose` | 0.58 ms (0.44) | 0.89 ms (0.68) | 5% |

  A line is fetched once per text box, not every frame, so this fits. The runner should still fetch
  a line in a frame with no other heavy work, or one frame ahead.
- **The real pipeline works.** `familiar.ink` went through inklecate v1.1.1 and inkcpp's compiler
  (3.2 KB), and plays correctly: variables, conditional and one-time choices, random variants and
  tags.
- **Heap: 22 KB after loading, 39 KB at the peak**, all from inkcpp growing its storage. Fixed limits
  (below) would turn this into fixed storage of about that size.

Known conflicts with the engine's rules, to settle in D1:

- **Heap during gameplay.** inkcpp's limits (`config.h`) are negative by default, which means "grow on
  the heap". Setting them positive gives fixed-size storage. `getline_alloc` also allocates each
  line's string. D1 checks that the heap stops growing once the limits are fixed.
- **Floats.** Allowed inside the vendored runtime (it is the story's own arithmetic). Game code still
  sees only ints, strings and bools from it.
- **Inline markup vs ink syntax.** ink uses `{}` for logic, so mid-line markup (pause, speed, colour)
  needs another delimiter, for example `<pause>`. ink passes this through as text, and our bake step
  turns it into commands.
- **inklecate is a toolchain dependency.** It would ship in the "-full" zips (docs/toolchain-plan.md),
  and the editor would call it. It is a downloaded binary: running it here needs the owner's approval
  (an attempt in D0 was blocked).

**Decision (owner, 2026-12-13): ink.** Vendor inkcpp with the alignment fix, and write no format of
our own. The basis: worst line 3.6 ms on the DSi, about 40 KB of heap that can be made fixed, and
118 KB of code (to be stated in the budget).

## D1 findings (2026-12-13)

- **Three bugs in inkcpp**, fixed locally and prepared as upstream branches (third_party/inkcpp/FORK.md):
  unaligned reads (D0), a missing `<time.h>` (D0), and fixed limits that didn't compile at all.
- **Nothing allocates while a story plays.** inkcpp gave every line's text its own `new char[]`;
  run-time strings now live in a fixed 2 KB block with a first-fit allocator (owner's choice,
  2026-12-13). The test counts zero allocations over 30 rounds of lines and choices.
- **The limits are per-game settings** (`DL_INK_*`, a game's `DEFINES`), with defaults about twice
  what *The Intercept*, a list-heavy mystery and `familiar.ink` used over 300 random play-throughs
  each (table in third_party/inkcpp/README.md). The first guesses were too small: *The Intercept*
  needs 144 runtime-stack entries against a guessed 64.
- **Storage per running story on the ARM9: about 20 KB** (globals 8.0 KB including the string block,
  runner 12.0 KB), allocated when the globals and runner are created.
- **Settled (2026-12-17): the story that grew without limit.** *Panique à Mandonez* (inkcpp's tests)
  gained about 35 runtime-stack entries per choice. Most of it was inkcpp: any story that loops back
  to a hub grew its stacks and globals on every choice or line, so a long game would have hit the
  fixed limits. Five fixes, one upstream branch (third_party/inkcpp/FORK.md, `fix/stack-growth`);
  `tests/third_party/test_inkcpp.cpp` plays a 1,000-choice loop and checks nothing grows. The rest
  is the story's: a tunnel left with `-> loop` keeps its frame, in inkle's runtime too.
- **The build step.** A story's rebuild costs about 1.7 s (mostly inklecate's start-up); an
  unchanged build doesn't rerun it. inklecate's error lines read `ERROR: 'NAME.ink' line N: ...`,
  which D5 must parse for the Output panel. The full zips carry inklecate since 2026-12-21
  (`tools/toolchain/inklecate.sh`, which CI also runs); it runs with
  `DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1`, so it needs no ICU library, with identical output.
- **For D3:** create the story, globals and runner when the scene loads (the 20 KB is heap), not
  when a conversation starts. Show each limit's use in the resource monitor (inkcpp's
  `statistics()`), and name the full limit on the crash screen; inkcpp's own messages for a full
  array don't say which.

## Pieces

**D1 Vendor inkcpp and the build step.** `third_party/inkcpp/` (runtime only, licence, README with
commit and local changes), credited in CREDITS.md. Fixed limits in its config. A build step turns
`dialogue/*.ink` into `.bin` in NitroFS. A test plays a small story on the PC host.

**D2 Text primitives.** `Label` reveal (visible characters, speed, events at markup points), layout
before reveal, the markup bake, the 9-slice frame node, screen anchoring for 2D/3D nodes. Every piece
has a scene-file form and inspector fields. The widget for the walkthrough, if one is made: the word
that jumps lines without pre-layout.

**D2 decisions (owner, 2026-12-17).** RichTextLabel is its own node (derived from Label);
markup is baked on the PC; markup colours are an engine limit, default 3 (archive/architecture.md,
"Dialogue"). The 9-slice frame (D2b) draws with hardware sprites, edges and centre repeated, not
stretched; the owner asked whether to support an image-layer form too. Answer given: not now
(sprites are cheap at dialogue scale: 24 of 128 for a 240x64 box, as built); add it only if a game runs
short of sprites. D2b needs the renderer to draw one node as several sprites at offsets (today
each collected sprite is one node at its own position, and a texture's frames share one size),
and the art converter to cut a frame image into pieces by margins in its import settings.
Anchoring: `Camera3D::unprojectPosition` (Godot's name) plus a node that follows a 2D or 3D target.

**D3 DialogueRunner.** The node: story asset property, `start(knot)`, `advance()`, `choose(i)`,
signals, tag events, reading and writing ink variables from game code, save and restore through
`DL_SAVE` (inkcpp has snapshots). The runner fetches the next line while the current one is
revealing, or splits a fetch over frames with a time budget. A line can cost 3.6 ms on the DSi,
enough to drop a frame in a busy 3D scene.

**D3 decisions (owner, 2026-12-18).**
- **Budgeted fetch.** `advance()` starts the next line's fetch, and the runner works on it for at
  most about 2 ms a frame. Usually the line arrives in the same frame; a long one arrives 1-2 frames
  later. Nothing is fetched ahead, so variables and tags never run ahead of the player. This needs a
  local inkcpp change (marked `duality:`, listed in its README): `runner_impl::advance_line` (a
  `while (_ptr) if (line_step()) break;` loop, then restore and `gc`) becomes resumable with a
  step budget. Its state is already in members; `clear_tags` runs only on a fetch's first slice.
- **The engine holds each story.** Each loaded story (story binary, globals, runner; about 20 KB plus
  the `.bin`, read from NitroFS `dialogue/NAME.bin`) lives in static storage. It is created the
  first time a DialogueRunner names it, while a scene loads, never during play. A DialogueRunner node
  is a handle to it, so story state survives scene changes. A story is unloaded only by a call.
- **Saves go into a buffer the game gives**, e.g. `uint8_t story[N]` in its `DL_SAVE` struct. A
  local inkcpp change writes the snapshot there instead of into `new unsigned char[]`
  (`snapshot_impl.cpp`, two places). A save that doesn't fit fails with the size it needed. Restore
  reads from the same buffer. Measure snapshot sizes for the README's three stories.
- **D3 now, D5 next**, on branch `dialogue-d3` (worktree `../duality-d3`). (The owner then had D3
  merged into main before D5, 2026-12-18.)

**D3 plan.** Chosen by the session; change if the owner objects:
- Node API: `story` (a story name, picked in the inspector from `dialogue/*.ink`), `start(knot)`,
  `advance()`, `choose(i)`, `choiceCount()` / `choiceText(i)`. Signals: `lineShown(text)`,
  `choicesOffered(count)`, `ended`, and `tagged(name, value)` for each tag of the line before
  `lineShown` (a tag is `name: value` or a bare `name`). `tag(name)` reads the current line's tag
  (a view reads `speaker` this way). Ink variables: `getInt` / `setInt`, `getBool` / `setBool`,
  `getString` / `setString` by name.
- The resource monitor shows each `DL_INK_*` limit's use (inkcpp's `statistics()`). The crash
  screen names the limit that filled up.
- Not in D3: ink `EXTERNAL` functions bound to game code, and variable observers. (F10b added the
  item functions: archive/architecture.md, "Items".)
- Steps: (1) the two inkcpp changes with tests (a budgeted fetch gives the same lines as a whole
  one, and a save fits or names its size); (2) story storage and the node, registered and with
  `///` docs; (3) tests on the PC host; (4) inspector story picker; (5) showcase: drive the `talk`
  scene from a story, measure in melonDS; (6) archive/architecture.md "Dialogue", Status line.

**D4 View templates.** Bottom box and speech bubble as template scenes, used in the showcase and
then in familiar.

**D4 decisions (owner, 2026-12-19).**
- **The editor copies a view into the game.** Templates live in `templates/dialogue/` (a scene,
  a script header and art per view, listed in its `template.json`); a command copies one view's
  files into the game folder, never over a file that exists. The copies are the game's to restyle.
  No new engine node types.
- **The bottom box shows the full set**: a 9-slice frame, a name plate from `#speaker`, a 32x32
  portrait picked by `#portrait` (else `#speaker`), the revealing line, and a bobbing "more" arrow
  once the line is shown.
- **Choices go in the box**, as `Button` rows: Up/Down and A, or a tap on a row. A speech bubble
  shows only its own speaker's lines; choices and the other lines go to the box.
- **Scope**: templates, the editor command and the showcase's `talk` scene on them. familiar adopts
  them in a session of its own.

**D5 Editor.** An ink tab (syntax colours, inklecate errors in the output panel) and a play-through
panel that runs the story on the PC host and shows lines, tags and choices. This matches the
"whole features" rule: D3 isn't done until this exists.

**D5 decisions (owner, 2026-12-18).**
- **The ink tab is read-only**, coloured like a scene's Source tab, with "Open in code editor"
  (editor-plan 5.10: text is edited outside). The editor rereads and recompiles a story when its
  file changes on disk. *Changed the same day after trying it:* the text is edited in the panel
  (vendored ImGuiColorTextEdit), as switching windows while testing was tiresome; the code editor
  stays for large edits. The ink limits are a folded table with each limit's peak.
- **The play-through runs inside the editor**: inklecate, then dlstory's bake and compile, then the
  same inkcpp runtime the DS uses, in the editor process. No game build, no window.
- **The panel shows** lines with their tags, clickable choices, the story's global variables
  (editable while playing), a knot to start from, and a step back. (Built as a save taken before
  each choice and restored, not a replay, so it stays exact where the story uses randomness.)
- inklecate's errors go to the Output and Problems panels; a click opens the file at the line.
