# Menus and touch

A DS player might hold the stylus or have both thumbs on the buttons, and a menu should work either way. In
duality you build it once. A **control** is a node with a box on the screen that a tap can hit and that the D-pad
can reach, and everything in this guide is made of controls.

If you need a title screen, a pause menu, options or save slots, the editor has them
[ready to copy](menus.md). This guide is for the menus that are your own.

## A first menu

We'll make a menu with three entries on the bottom screen, where the stylus works.

1. Make a new scene with Ctrl+N, click 2D scene, and name the root `Title`.
2. In the canvas toolbar, click the button that says Both screens and choose Bottom screen.
3. Add a {doc}`VBoxContainer <../reference/vboxcontainer>` called `Menu` at (128, 96), the middle of the screen, and
   set its `separation` to 6. It stacks its children in a column with that many pixels between them, so you don't
   have to place each one.
4. Under `Menu`, add a {doc}`Button <../reference/button>` called `Play`. Set its `size` to (96, 18) and turn on
   `autofocus`.

A Button is only a box, and it draws nothing. What the player sees are its children:

5. Under `Play`, add a {doc}`Label <../reference/label>` with the `text` Play, the `position` (0, -4) and `align`
   Center.
6. Add a second Label under `Play`, with the `text` `>` and the `position` (-44, -4). Name it `Focus`.

That name matters. One control at a time has the **focus**, which means that it's the one the A button will press. A
child called `Focus` shows only while its control has it, so the `>` marks the chosen entry without any code. A
picture works as well as a Label.

7. Select `Play` and press Ctrl+D twice to copy it. Name the copies `Options` and `Credits`, change their texts, and turn off
   their `autofocus`, which gives a control the focus when the scene starts.

Press F5. Up and Down move the marker, and so does a tap.

![The three entries in a column, with the marker beside Play](media/first-menu.png){.ds-screens}

The entries don't do anything yet. A Button sends the signal `pressed` when the player presses A or Start while it
has the focus, or taps it. A tap counts when the stylus is lifted, so a player who slides off the button first has
changed their mind. Connect each button's `pressed` in the Signals tab, or in the root's script:

```{code-block} cpp
:caption: source/title.h

void ready() override
{
    play->pressed.connect<&Title::onPlay>(this);
}
void onPlay() { tree()->changeScene("level1", Transition::fade(20)); }
```

Here `play` is a `NodeRef<Button>` that you set in the Inspector.

Set a button's `disabled` for a choice that isn't available now, such as Continue without a save. To leave it out
altogether, turn off its `visible` and call `queueSort()` on the container, which closes the gap. The buttons can
also make a sound, chosen in `focusSound` and `pressSound`.

## Other controls

| Control | For |
|---|---|
| {doc}`TextureButton <../reference/texturebutton>` | a button drawn from one picture, with a frame each for normal, pressed, focused and disabled |
| {doc}`HSlider <../reference/hslider>`, {doc}`VSlider <../reference/vslider>` | a value the player sets, such as a volume |
| {doc}`TextureProgressBar <../reference/textureprogressbar>` | a value the player only sees, such as health |
| {doc}`Keyboard <../reference/keyboard>` | typing a name |
| {doc}`HBoxContainer <../reference/hboxcontainer>`, {doc}`GridContainer <../reference/gridcontainer>` | controls in a row or in a grid |

A slider is a box too. Give it a Sprite2D for the track and another named `Grabber` for the knob, which the slider
moves to show its value.

## Where the focus goes

The D-pad moves the focus to the nearest control in the direction pressed. That's right for a column or a grid, and
now and then wrong for a menu with a looser layout. Each control has four properties for such cases,
`focusNeighbourUp`, `focusNeighbourDown`, `focusNeighbourLeft` and `focusNeighbourRight`. Set one and the D-pad
goes there instead. They also make a menu wrap around. Set the last entry's `focusNeighbourDown` to the first, and the
first entry's `focusNeighbourUp` to the last.

A script moves the focus with `play->grabFocus()`. To have something happen as the player moves through the entries,
such as a description that changes, connect to `focusEntered`.

If your game has a camera, put the menu under a {doc}`CanvasLayer <../reference/canvaslayer>`. A touch is a place on
the screen, and controls that scroll with the world would no longer be under it.

## A window over a window

In a role-playing game you choose a character, a window with commands opens over the first one, and Skills opens a
third. The D-pad should then stay in the newest window, and B should go back to the entry you came from. A control
with `focusScope` turned on does both. The `camp` scene in `examples/showcase` is such a menu:

![Three windows: the party, the commands for Bram, and his two skills on top](media/camp-windows.png){.ds-screens}

To add a window like that to your own menu:

1. Add a control for the window. {doc}`NinePatchRect <../reference/ninepatchrect>` is one that draws a frame.
2. Turn on its `focusScope` and turn off its `visible`.
3. Put its buttons inside it.

Your script only has to show it:

```{code-block} cpp
:caption: source/camp_menu.h

void onMember() { commands->visible = true; }
```

Showing the window moves the focus to its first button, or to the one with `autofocus`. Until it closes, the D-pad
and the stylus reach nothing outside it. B hides it, and the focus returns to the member who was chosen. To decide
for yourself what B does, for example to ask "Quit without saving?", turn off `closeOnCancel` and connect to the
window's `cancelled`.

Place windows so that they don't cover each other's text. The DS draws every Label in front of every window frame, so
the text of a covered window shows through. If a window has to cover another, hide the other one's Labels while it's
open.

## A list longer than the screen

An inventory of forty things doesn't fit on 192 lines. A {doc}`ScrollContainer <../reference/scrollcontainer>` shows
part of a long list and scrolls it:

1. Add a ScrollContainer and set its `size` to the part of the screen the list may use.
2. Put one VBoxContainer in it, or a GridContainer.
3. Put the items in that, as Buttons.

The `shelf` scene in `examples/showcase` has one of each, a list of 20 things and a grid of 24:

![A list scrolled down to Feather, beside a grid of numbers with three to a row](media/shelf-list.png){.ds-screens}

The D-pad walks down the list and on to the items below the box, and the list follows. The stylus drags it, also
when the drag begins on a button, and a flick keeps it moving for a moment.

An item that doesn't fit the box whole is hidden until it does, so items appear and disappear one at a time at the
edges. Choose a height for the box that holds a whole number of rows. With `pageSnap` on, the list turns whole pages,
and `page()` and `pageCount()` give your script the numbers for a "page 1/2".

A script can find out which button was pressed without a function for each. The pressed one always has the focus:

```{code-block} cpp
:caption: source/shelf_menu.h

void onPressed()
{
    const Control *item = tree()->gui().focus();
    debug::log("%s", item->name());
}
```

## Taps, drags and flicks

Some games use the stylus for more than menus, to drag a card, fling a stone or draw. Reading that from the
stylus's position takes some care, since a hand is never quite still and every tap is also a tiny movement. duality
sorts it out and tells you which **gesture** it was. To get the gestures made on one part of the screen, add a plain
{doc}`Control <../reference/control>` of that size and connect its signal `guiInput`:

```{code-block} cpp
:caption: source/pond.h

void onGesture(const input::Gestures &g)
{
    if (g.tap)
        stone->position = {fx12(g.x), fx12(g.y)};
    if (g.dragging)
        stone->position += Vector2{fx12(g.deltaX), fx12(g.deltaY)};
    if (g.flick)
        velocity = g.flickVelocity / 60; // from pixels a second to pixels a frame
}
```

| Field | True when |
|---|---|
| `tap` | the stylus was lifted soon after it came down, without moving |
| `doubleTap` | a second tap followed close to the first (`tap` is true as well) |
| `longPress` | the stylus has rested in one place for half a second |
| `dragging` | a drag is under way, on every frame until the stylus is lifted |
| `dragEnded`, `flick` | a drag was let go, and for `flick`, at speed |

The control where the touch began hears the whole gesture, even when a drag leaves its box. A script that needs no
control can ask `input::gestures()` in `process()` for the same thing.

The first tap of a double tap arrives as an ordinary tap, right away. Waiting to see whether a second one comes would
make every tap feel late. So let the double tap add to what a tap does (a tap selects, a double tap uses) instead of
replacing it.

A finger or a worn screen may need more tolerance. The distances and times are in Project settings, on the Input map
tab, under Stylus gestures.

How all this works inside, and in which order a frame handles it, is on the internals page
{doc}`GUI and input <../internals/gui-and-input>`.

## Try it

In `examples/showcase`, `run pc camp` opens the windows, `run pc shelf` the lists, and `run pc skim` a pond with a
stone to tap, drag and flick. The pond names each gesture as you make it, so it's a good place to try the settings.
