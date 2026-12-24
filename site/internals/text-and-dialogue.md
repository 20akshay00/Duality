# Text, dialogue and localization

Text on the DS is drawn by the CPU into background tiles. Duality draws each `Label` into its own run
of tiles on the screen plan's Labels layer, and only when its text changes. On top of that sit rich
text with a reveal, conversations written in ink, a message log for one line after another, and a
string table per language. All parsing happens on the PC. The DS reads baked text and never sees a
markup tag or a JSON file.

## Labels

`render/text/label_text.h` draws one line or box of text into the Labels layer. It knows no nodes.
The renderer passes each Label's text, font, colours and position as a `TextBox`, and the Label keeps
the `TileStrip` that says how it is drawn now. Per screen the layer keeps up to 15 text palettes,
one per distinct set of ink, outline and markup colours, counted by use. Tiles are handed out as
strips, first fit, from a copy in RAM into which the strips are drawn, and the renderer copies the
tiles drawn since the last frame in the next vertical blank. A label redraws only when its text,
font or width change. Measured in melonDS, seven unchanged labels cost 99 µs a frame and a redrawn
label about 150 µs.

A Label's text from a scene file stays in the scene's data, and the Label points at it, so its length
has no limit. Text set by a script is copied into the Label's 47-byte buffer and cut there, which the log
says once per label. With a `width` the text wraps, by the layout code rich text uses, and a newline
breaks a line with or without one. A Label keeps the measurements of its lines but not where they break,
so a redraw lays the text out again. Lines past the sixteenth are left out and logged.

Fonts are converted from BDF files at build time and keep characters 32 to 255, the Latin-1 range.
Accented capitals reach above the line and cedillas below it, so a strip records its `rise` and
`drop` and grows by that much, while ASCII text keeps exactly its old strip. The debug text has its
own layer, font and palette.

Two labels share the text layer by rows of 8-pixel cells. Two labels whose rows meet in one cell
row cut into each other, so text views keep their lines on 8-pixel rows.

## Text in the world

A `WorldLabel2D` is a `Label` drawn as a sprite, for damage numbers, name tags, and signs. `SpriteText`
(`render/2d/sprite_text.h`) draws the text once into a 4bpp texture of the smallest hardware sprite
size that holds it, at most 64x32 pixels, with the routine that draws lines on the text layer. The
renderer then treats it as any sprite: it scrolls with the camera, sorts by `zIndex`, turns, scales, and
takes `modulate`. Its position is the text's middle, so a scaled number grows about its centre.

The pictures stay in RAM, because the copies made for a tinted quad or a sprite with its own alpha are
drawn from them. They share one pool (`DL_WORLD_LABEL_KB`, 16 KB by default) outside scene memory. Labels
with the same two colours share a sprite palette. A bitmap copy remembers the version of the pixels it was
made from (`Texture::pixelsVersion`), so new text reaches a number that is fading.

Labels that fade at different alphas each need a bitmap copy, drawn again every frame. Numbers that rise
and then disappear are drawn once.

## Rich text

`RichTextLabel` derives from `Label` and adds its own 255-byte buffer, lines wrapped at a `width`,
and a reveal at `revealSpeed` characters a second, with signals for each character, for named events
and for the end. Lines are laid out when the text, font or width change (`render/text/text_lines.h`),
so a word never moves in the middle of a reveal. A reveal draws only the new characters and uploads
only the tile rows they touch.

Markup is written in tags like BBCode (`[color]`, `[wait]`, `[speed]`, `[event]`) and baked on the
PC into codes below 0x20 (`render/text/markup_codes.h`), by the scene converter for a
RichTextLabel's text and by dlstory for an ink story. A bad tag is a build error. A markup colour
costs bitmap colours. A palette covers an 8x8 cell and letters of two colours share cells, so each
text palette keeps `DL_MARKUP_COLORS` (3 by default, at most 12) more entries, which bitmaps lose.

## Dialogue

Writers use ink, inkle's language for branching stories. inkcpp, a C++ runtime for ink, is vendored
in `third_party/inkcpp/` with local fixes and its limits as `DL_INK_*` settings. The build runs
inklecate, ink's compiler, to JSON and then `tools/dlstory`, inkcpp's compiler, to
`dialogue/NAME.bin` in the ROM's files. The runtime adds about 118 KB of ARM9 code to a game that
plays a story, and the linker drops it from one that does not.

The engine holds each story (`duality/story/`, a layer beside audio and save data). `story::load`
makes inkcpp's globals and runner, the file plus about 20 KB, the first time a runner enters the tree
with that story, and keeps them until the game unloads it, so variables and the place in the story
survive scene changes. At most `DL_STORIES` (2 by default) are loaded at once. Playing a story
allocates nothing.

`DialogueRunner` (`nodes/dialogue/`) plays a story and draws nothing. It emits `lineShown`, `tagged`
for each ink tag before its line, `choicesOffered` and `ended`, and the game calls `advance()` and
`choose(i)`. A line can cost 3.6 ms on the DSi, so `advance()` runs the fetch in slices of at most
2 ms a frame until the line is complete. Nothing is fetched ahead, so variables and tags never run
ahead of the line on screen. A save writes the story's state into a byte array in the game's save
data without allocating, and a restore makes new globals and a new runner, so it belongs in a scene
load.

The views that draw a conversation are templates a game copies in and owns
(`templates/dialogue/`): a `DialogueBox` with a frame, name plate, portrait, revealing text and
choice buttons, and a `SpeechBubble` that follows its speaker with a `ScreenAnchor2D`. A view finds
its runner by story name with `DialogueRunner::playing(story)`, on either screen, so a box in a
bottom-screen scene serves a runner in the top one. Frames are `NinePatchRect`s, one hardware sprite
per piece. Their edges repeat in pieces of 64, 32, 16 and 8 pixels and never stretch.

## The message log

`MessageLog` (`nodes/2d/text/message_log.h`) shows one line after another, as RPGs and tactics
games report a fight. Its Label children are its lines, so the scene file sets their positions,
fonts and colours. A posted line appears on the last Label, and older lines move up one. In wait mode
each line waits for `nextAction`, and in auto mode each stays `lineSeconds`, counted in whole frames.
`idle` fires when the last line is done, so a turn can post its lines and `co_await log->idle`. The
queue holds 16 lines inside the node, and one more stops the game with a message naming the log.

## Localization

`strings.csv` in the game's folder has a `key` column and a column per language, the first being the
default. dlscene writes `strings/languages.bin` and one table per language into the ROM's files: the
keys' FNV-1a hashes sorted, offsets, and the text as Latin-1 with markup baked. The keys themselves
are not in the ROM. A key is found by binary search on its hash, and the build stops on two keys with
one hash. An empty cell takes the first language's text, with a warning.

`translation::init()` loads the console's language, or the first, into one block the size of the
largest table, the only allocation. `setLanguage(code)` takes effect at the start of the next frame,
so no node reads a half-changed table. A Label's text is its key, and the Label keeps a pointer into
the table with the revision it was looked up at. Whatever reads the text looks it up again if the
revision moved, so a stale pointer is never read. Every node gets `engineLanguageChanged()` and then
the game's `onLanguageChanged()`, in a pass before `process()`. A story translates as a file beside
it, `dialogue/NAME.fr.ink`, and a loaded story keeps its language until the game reloads it.

The scene converter, dlstory and the strings run turn UTF-8 into Latin-1 before baking markup, and a
character outside Latin-1 is a build error that names it. A Label's text shaped like a key that is
not one is a build error with a suggestion.

## Decisions

**Markup baked on the PC.** The DS never parses a tag, and a bad tag stops the build instead of
showing on screen. The cost is that text set from code is not read for markup.

**A node for rich text.** `RichTextLabel` is its own node, and the reveal and wrapping were kept out
of `Label`, because a scene may hold 128 Labels of 47 bytes each.

**Wrapping in `Label`.** `width` later moved into `Label`, because a Label can wrap without keeping its
line breaks. The reveal and markup stay in `RichTextLabel`.

**World text as sprites.** The text layer redraws a label whenever it moves within an 8x8 cell, it sits in
front of every sprite, and labels that overlap cut into each other by whole cells. A sprite moves without
redrawing and overlaps cleanly. Measured in melonDS, sixteen rising numbers with a new one every three frames
took 0.26 ms a frame less to render than the same numbers as Labels (3.21 ms against 3.47 ms for the whole
picture, in the worst second), although the Labels stayed put on the screen while the sprites scrolled. The
cost is one of the 128 sprites per label, its sprite memory, and a limit of 64x32 pixels.

**Ink and inkcpp.** Writers get an established language and inkle's tools, and duality defines no
dialogue format of its own. The cost is 118 KB of ARM9 code in a game with a story, and a .NET
program, inklecate, in the build.

**Views as templates.** The engine has no dialogue box node. A game copies in a view and changes its
scene, script and art freely, so the look stays the game's.

**Latin-1.** Fonts keep the 224 characters from 32 to 255, and the converters turn UTF-8 into Latin-1
before markup is baked, because a markup code's argument bytes go up to 255. The cost is that a
language outside Latin-1 needs a different encoding first.

## Folders

- `duality/render/text/`: fonts, label strips, layout, markup codes, debug text
- `duality/render/2d/sprite_text.*`: text drawn into a sprite
- `duality/nodes/2d/text/`: `Label`, `WorldLabel2D`, `RichTextLabel`, `MessageLog`
- `duality/story/`, `nodes/dialogue/`: loaded stories and `DialogueRunner`
- `duality/translation/`: the string table and the current language
- `duality/asset_pipeline/strings/`: `strings.csv` into tables
- `third_party/inkcpp/`, `tools/dlstory/`: the ink runtime and its compiler
- `templates/dialogue/`, `templates/messages/`: the views a game copies in
