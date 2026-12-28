# A longer stage

The finished stage is 768 pixels wide, three times what a screen can show. The level grows first, and then a camera
follows the knight along it.

## Three screens of stage

Go back to `stage.tmj` in Tiled:

1. Choose Map > Resize Map and set the width to 48. Leave the offset at 0, so that everything stays where it is.
2. Paint the two rows of boards on to column 47.
3. Paint the curtain again in column 47, in rows 0 to 9.

There's a lot of empty stage now. Add hills of your own if you like, but leave columns 18 to 37 empty, because
the last chapter puts a rock and a castle there.

## The camera

A {doc}`Camera2D <../reference/camera2d>` decides which part of the level a screen shows. Add one inside
`Actor`, so that it moves along with the knight, call it `Camera`, and set:

| Property | Value | Why |
|---|---|---|
| `screens` | Top | the bottom screen gets something of its own later, which mustn't scroll |
| `limitLeft` | 0 | the view stops at the left curtain |
| `limitRight` | 768 | and at the right one |
| `limitTop` | 0 | |
| `limitBottom` | 192 | the view doesn't rise when the knight jumps |

Press F5 and run to the right. The stage scrolls once the knight reaches the middle of the screen, and stops when
the curtain comes into view.

## A backdrop far away

The backdrop scrolls at the same speed as the boards, so the moon looks as if it's nailed to them. It also runs
out, since it's only 512 pixels wide. Things in the distance should move more slowly:

1. Add a {doc}`Parallax2D <../reference/parallax2d>` under `Theatre`, and call it `Far`.
2. In the Scene panel, drag `Backdrop` onto `Far`, so that it's inside.
3. Set the `scrollScale` of `Far` to (0.4, 1).

Whatever is inside a Parallax2D scrolls at that part of the camera's speed. The camera travels 512 pixels from one end to
the other, so the backdrop moves 0.4 times that, about 205. With the 256 pixels that are always in view, it
needs 461, and 512 is enough.

The sky, the moon, and the hills are one picture and move together. Hills in front of a slower sky would need a third
layer, and both of this screen's layers are taken. Sprites can move at a speed of their own as well, so a few clouds or
trees could give you one more distance.

## The spotlight

The play ends when the knight steps into the light:

1. Add an {doc}`Area2D <../reference/area2d>` under `Theatre`, and call it `Spotlight`. Set its `shape` to Rect,
   its `halfSize` to (12, 32), its `position` to (688, 128), and its `mask` to 1. Bodies start out on layer 1, so it now notices the
   knight.
2. With `Spotlight` selected, press Ctrl+Shift+A to put a whole scene inside it, and choose `light_picture`. It's one
   of the ready-made pictures, three sprites that make up the beam.
3. Add a {doc}`CanvasLayer <../reference/canvaslayer>` under `Theatre`, and call it `Hud`. What's inside it stays put while the camera moves.
4. Add a {doc}`Label <../reference/label>` inside `Hud`, and call it `Message`. Set its `text` to `Get to the spotlight` and
   its `position` to (8, 6).

Attach a script to `Spotlight`, with the class name `Spotlight`:

```{code-block} cpp
:caption: source/spotlight.h

#pragma once

#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"

/// The end of the play.
class Spotlight : public Area2D
{
    DL_NODE(Spotlight, Area2D)

public:
    /// The line of text at the top.
    NodeRef<Label> message;

    /// Ends the play (connected to bodyEntered).
    void reached(PhysicsBody2D &) { message->setText("The end. Bravo!"); }
};
```

Choose `Message` in its `message` list. Then connect its `bodyEntered` signal, in the Signals tab, to `reached` on
`Spotlight` itself. An Area2D sends `bodyEntered` when a body such as the knight walks into it.

Press F5, jump the hill and the gap, and take a bow.

![The knight has run through the spotlight at the right end of the stage, and the text says The end. Bravo!](images/scrolling.png){.ds-screens}

That's a complete platformer, with a level you can keep drawing on. The bottom screen is still empty, though, and the
DS has a stylus.
