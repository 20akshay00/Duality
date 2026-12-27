# Conversations

The player walks up to someone and presses A. A box opens with a face and a name, the text appears letter by letter,
and a question offers three answers, each leading somewhere else. A conversation like that has three parts in duality:

- The **story** is what everyone says and which answer leads where. You write it as text, in a language called ink
  made for branching dialogue.
- The **runner**, a {doc}`DialogueRunner <../reference/dialoguerunner>` node, plays the story. It hands out one line
  at a time, and waits when there's a choice.
- The **views** draw it: a dialogue box and a speech bubble. The editor copies them into your game as ordinary
  scenes, for you to restyle.

The examples come from the `talk` scene in `examples/showcase`. A box walks to and fro in 3D on the top screen with a
speech bubble over it, and a dialogue box on the bottom screen shows the rest of the conversation and its choices.

![The talk scene on the PC host: the Guide's line in the dialogue box, with name plate and
portrait](media/talk-box.png){.ds-screens}

## A first story

A story is a file in your game's `dialogue/` folder whose name ends in `.ink`. The showcase's starts like this:

```{code-block} text
:caption: examples/showcase/dialogue/talk.ink

VAR asked = 0

-> start

=== start ===
This box down here is a [color=gold]DialogueBox[/color], one of duality's dialogue views. #speaker: Guide
And I'm a SpeechBubble! I show only lines tagged with my name. #speaker: Box
-> menu
```

Each plain line of text is one line of dialogue. `=== start ===` begins a knot, ink's name for a
section you can jump to, and `-> menu` jumps. Text after `#` is a tag, data for the game that the
player never sees. The views read `#speaker` to decide who says the line, and you can add any tags
of your own. Ink's own documentation, *Writing with Ink* on inkle's site, covers the language; the
showcase uses a small part of it.

The build puts the story into the game. A mistake in the ink stops it with the file and line, and so does a tag in
square brackets that duality doesn't know.

You can try a story without building. Double-click `talk.ink` in the editor's FileSystem panel and the Story panel
opens, with the text on the left and the story playing on the right. It plays on the
engine's own ink runtime, so it behaves as it will on the DS. Click a choice to take it, step back to
try another, start from any knot, and change the story's variables while it plays. Saving with Ctrl+S
compiles the story again, marks errors on their lines, and starts the play-through over.

## The runner

Add a DialogueRunner to your scene and set its `story` to the file's name, without `.ink`. In the showcase's
scene file that is:

```{code-block} json
:caption: examples/showcase/scenes/talk.scene.json

{ "name": "Story", "type": "DialogueRunner", "parent": ".", "props": { "story": "talk" } }
```

If the story should begin as soon as the scene loads, turn on `autostart` and set `knot` to where it starts.
Otherwise a script starts it, here with `story` as a `NodeRef<DialogueRunner>`:

```{code-block} cpp
:caption: examples/showcase/source/talk.h

story->ended.connect<&Talk::storyEnded>(this);
story->start("start");
```

From there the runner tells the game what happens through signals. `tagged` comes once for each tag on a line,
`lineShown` brings the line's text, `choicesOffered` says how many choices wait, and `ended` says the story has
nothing more to say. The game answers with `advance()` for the next line or `choose(i)` for a choice. The view
templates below do all of that for you, so the script above only starts the story and starts it again after
`ended`.

A story stays loaded when the scene changes, with its variables and its place. A runner with the same
`story` in the next scene carries on where the last one stopped, which suits a conversation that
moves from a town to a house. `DialogueRunner::unloadStory("talk")` lets it go. Two stories can be
loaded at once by default (Project Settings > Engine limits > Stories), and only one runner per story
may be in the tree.

## A view from a template

1. In the editor, choose Templates > Dialogue and then Dialogue box or Speech bubble. The view's scene, script and art
   are copied into your game, and the scene opens. A file your game already has is never copied over, so adding a view
   again after you've restyled it loses nothing.
2. Go back to your own scene and drag the view's scene onto a node in the Scene panel, to put an instance of it there.
3. Set the instance's `story` to the same name as the runner's.

The showcase has a `dialogue_box` in its bottom-screen scene, and a `speech_bubble` on a CanvasLayer in its top-screen
scene:

```{code-block} json
:caption: examples/showcase/scenes/talk_box.scene.json

{ "name": "Box", "instance": "dialogue_box", "parent": ".", "props": { "story": "talk" } }
```

```{code-block} json
:caption: examples/showcase/scenes/talk.scene.json

{ "name": "Bubble", "instance": "speech_bubble", "parent": "Hud",
  "props": { "target": "../../Speaker", "story": "talk", "speaker": "Box" } }
```

Neither view points at the runner. Each finds it by story name with `DialogueRunner::playing("talk")`,
on either screen, which is how a box in the bottom screen's scene shows a story played by the top
screen's runner. Several views can show one story.

The bubble is a {doc}`ScreenAnchor2D <../reference/screenanchor2d>`: its `target` is the 3D box, and it
follows the box's place on screen every frame. It takes the lines whose `#speaker` tag matches its
`speaker` exactly, so `#speaker: Box` goes to this bubble. It sizes its frame to the whole line before
the text starts to appear, so the bubble never grows in the middle of a word. The dialogue box takes
every other line, and leaves a line alone when a bubble on either screen speaks for its speaker.

![The Box's line in its speech bubble, over the box walking in 3D](media/talk-bubble.png){.ds-screens}

## Changing its look

The copied files are yours to edit. The box's script, `source/dialogue_box.h`, finds its parts by
name (NamePlate/Name, Portraits, Line, More, TapArea, Choices), so you can move, resize and repaint
them in the scene as long as the names stay. Its first comment lists them.

The frames are {doc}`NinePatchRect <../reference/ninepatchrect>`s. The import setting beside the
image, `box.import.json`, says how wide the four borders are:

```{code-block} json
:caption: art/dialogue/box.import.json

{ "ninePatch": [16, 16, 16, 16] }
```

The corners stay as drawn, and the edges and centre fill the rest. The edges never stretch. They repeat in
pieces of 64, 32, 16 and 8 pixels, so draw edges that still look right when repeated (a plain border, a pattern
that tiles), and give frames sizes in whole multiples of 8. Each piece is one hardware sprite, and an engine has
128 of them, so a large frame made of many small pieces eats into what your game has for everything else.

The line itself is a {doc}`RichTextLabel <../reference/richtextlabel>`, which wraps at its `width`
and reveals the text at `revealSpeed` characters a second (0 shows it at once). Ink lines and the
label's own text can use four tags:

- `[color=gold]...[/color]`, with a name (white, black, gray, red, green, blue, yellow, gold,
  orange, purple, cyan, pink) or a value like `#ffd040`
- `[wait=0.5]`, a pause in the reveal, in seconds
- `[speed=2]...[/speed]`, the reveal faster or slower by that factor
- `[event=thunder]`, which emits the label's `revealEvent` with the name when the reveal reaches it,
  for a sound or a shake at the right word

The build turns these tags into codes, so the DS never reads a tag and a misspelled one stops the
build. Text set from your own C++ isn't read for tags.

Coloured words cost colours elsewhere. Text and bitmaps share the background palette, so each
`[color]` that a RichTextLabel can show at once takes 15 of the 224 colours that bitmaps have. The
default of 3 leaves bitmaps 179. Project Settings > Engine limits > Markup colours changes it, from 0
(no coloured text, every colour for bitmaps) to 12.

A portrait is a Sprite2D under Portraits named after the speaker. The box shows the one whose name
matches the line's `#portrait` tag, or its `#speaker` tag when there is no `#portrait`, ignoring case,
so `#speaker: Guide` shows Portraits/Guide and `#portrait: guide_angry` another face for the same
name. A line with no matching portrait gives its room to the text.

## Choices

In ink, a line starting with `+` and its text in square brackets is a choice:

```{code-block} text
:caption: examples/showcase/dialogue/talk.ink

=== menu ===
What would you like to know? #speaker: Guide
+ [About the bubble.]
    ~ asked = asked + 1
    I size myself to each line before it appears, so I never jump. #speaker: Box
    -> menu
+ [How often I asked.]
    You asked about the bubble {asked} {asked == 1: time|times}. #speaker: Guide
    -> menu
```

The dialogue box shows the choices as buttons, one row each. The player picks with Up, Down and A, or
taps one. The template has four rows, and a story that offers more stops the game with a message
saying so. Copy the last row one row lower for each one you need, up to eight. While the box offers the
choices, the bubble keeps the question showing.

![The choices in the dialogue box](media/talk-choices.png){.ds-screens}

A view of your own reads the choices from the runner. `choicesOffered` gives the count,
`choiceText(i)` each text, and `choose(i)` takes one, the first being 0.

## The story and the game

A tag is the simplest way for a story to make something happen in the game. Connect to `tagged` and
act on the tags you defined:

```{code-block} cpp
:caption: source/cellar.h

story->tagged.connect<&Cellar::onTag>(this);

void onTag(const char *name, const char *value)
{
    if (std::strcmp(name, "camera") == 0)   // #camera: door
        moveCameraTo(value);                 // a function of your own
}
```

A tag comes before its line's `lineShown`, so the camera moves before the line appears.

A story can also give and take items and read and change the game's progress, through functions every story has.
`has_item`, `item_count`, `give_item` and `take_item` work on a bag, and `get_flag`, `set_flag` and `add_flag`
on the game's flags. The guide {doc}`Monsters, items and flags <game-data>` explains both. Tell the runner which
bag and flags they mean, usually the ones in your save data:

```{code-block} cpp
:caption: examples/showcase/source/talk.h

story->useItemBag(satchelSave.items);
DialogueRunner::useGameFlags(satchelSave.flags);
```

The showcase's potion choice then reads:

```{code-block} text
:caption: examples/showcase/dialogue/talk.ink

+ [A potion, please.]
    ~ temp given = give_item("potion", 1)
    ~ add_flag("potions_asked", 1)
    {given > 0: Here you are: your satchel holds {item_count("potion")} now.|Your satchel can't hold another potion.} #speaker: Guide
```

The build checks `"potion"` against `data/items.json` and `"potions_asked"` against
`data/flags.json`, and reports a name that isn't there at its line in the story. The Story panel gives
the play-through a scratch bag and scratch flags, so you can try these choices in the editor too.

Keep anything your C++ code reads in a flag rather than an ink variable. A flag has one copy, in the
save data, and C++ reads it as `satchelSave.flags.get(tables::flags::potions_asked)`. An ink variable
such as `asked` lives inside the story, and you reach it by name with `getInt("asked")` and
`setInt`, which is fine for what only the story cares about. Your game can't add functions of its
own for ink to call yet; a tag does that job.

## Saving and languages

To save in the middle of a story, keep its variables and its place in your save struct, as an array of bytes:

```{code-block} cpp
:caption: source/progress.h

struct Progress
{
    uint8_t talk[1024];
    int talkSize = 0;
};
DL_SAVE(Progress, talk, talkSize)

progress.talkSize = story->save(progress.talk, sizeof progress.talk);
```

An array too small stops the game on the crash screen with the size it needs. `restore()` puts the
story back. It builds the story's state afresh, which takes a moment and some memory, so call it while
a scene loads, never in the middle of play. After it, `advance()` shows the line after the one that
was showing, or the choices that were offered come again.

A translation sits beside the story as `dialogue/talk.fr.ink`, with the language codes from your
`strings.csv`. A runner loads the current language's story when there is one. A loaded story keeps its
language, so after a language change, call `reloadStory()` in `onLanguageChanged()` and start again.
Its variables and place are lost, because the two translations can't share them. Ink text, like all
duality text, is Latin-1, and a character outside it is a build error that names it.

## What it costs

- ARM9 code: the ink runtime adds about 118 KB to a game that plays a story, and nothing to one that
  doesn't
- RAM: each loaded story takes its file plus about 20 KB, for as long as it stays loaded
- time: fetching one line can take 3.6 ms on a DSi, so `advance()` spreads the work over frames, at
  most 2 ms each, and a long line can appear a frame or two after the press
- playing a story allocates nothing; `restore()` does, which is why it belongs in a scene load

The design behind these numbers, and why ink was chosen, is on the internals page
{doc}`Text, dialogue and localization <../internals/text-and-dialogue>`.

## Try it

In `examples/showcase`, run `run pc talk`. A shows the next line, Up and Down with A pick a choice,
and L switches to French. Ask for potions, then press X to save and Y to load the count back. The
replay `replays/talk_views.txt` plays the opening and a choice the same way every time. Then open
`talk.ink` in the Story panel, add a choice, and play it through before you build.
