# One world, two screens

In Falling Catch, a cup leaves the shelf on the top screen and lands on a cushion on the bottom one.
The DS draws its two screens separately, each 256 pixels wide and 192 high (the course shows
[how](../onboarding/screens.md)), so something has to join them up.

duality does it by letting a scene cover both screens as one tall world. The top screen shows y 0 to 191, and the
bottom screen starts at y 256. The 64 pixels in between stand for the hinge, so a falling cup disappears for a
moment and comes out below, as if it had passed behind it. Every new scene works this way, so we only have to
put things at the right height.

## The two backgrounds

First the shelf, on the top screen:

1. In the Scene panel, click 2D scene. The scene gets its first node, the **root**, which everything else goes
   inside.
2. Double-click the root's name and call it `Game`.
3. Press Ctrl+A to add a node inside it, pick {doc}`Background2D <../reference/background2d>`, a node that shows
   a large picture, and name it `Shelf`.
4. In the Inspector, choose `shelf` as its `texture`.

The shelf and the wall behind it fill the top screen. A Background2D's position is its top-left corner, and this one is at (0, 0).

Then the room below, on the bottom screen:

1. Select `Game` and add a second Background2D, called `Room`.
2. Set its `texture` to `room` and its `position` to (0, 256), where the bottom screen starts. The canvas
   still shows nothing new.
3. Set its `screens` to Bottom, and the room appears.

`screens` says which screens may show the picture, and it starts as Top. Each screen has its own video memory, and
the picture is copied into the memory of every screen it may appear on. duality asks you to choose, so that no
memory goes to a picture that never shows there.

Press F5 to run the game. The editor asks for the scene's name first, so call it `play`. It then asks whether the
game should start in that scene. Press Use play. After a short build, the game opens with both pictures.

## A mouse on actions

The player moves the mouse with Left and Right. A script could ask about those two buttons, but then a player who
would rather use Y and A is out of luck. So we name what the buttons do, and the script asks for the name. Such a
name is an **action**:

1. Open Project > Project settings and go to the Input map tab.
2. Type `left`, press Add, and click the Left button's chip beside it.
3. Add `right` the same way, on the Right button.

The actions are saved in the project's `input.json`, and changing a button there changes no code.

Next, the mouse. It has to notice things landing on its cushion, which is what an {doc}`Area2D <../reference/area2d>`
does:

1. Add an Area2D under `Game`, name it `Mouse`, and set its `position` to (128, 402), near the bottom of the
   bottom screen.
2. Set its `shape` to Rect and its `halfSize` to (18, 3). That makes a thin strip about as wide as the cushion,
   so things have to land on it from above.
3. Drag `mouse.png` from the FileSystem panel onto `Mouse` in the Scene panel. The editor adds a
   {doc}`Sprite2D <../reference/sprite2d>` inside it, a node that shows a small picture.
4. Set the sprite's `position` to (0, 8), measured from the mouse, so the cushion in the picture sits on the strip.
5. Set the sprite's `screens` to Bottom. Sprites start on the top screen too.

To make it move, right-click `Mouse` and choose Attach script. Keep the class name `Mouse` and press Create. The
editor writes `source/mouse.h` with an empty class, which you fill in:

```{code-block} cpp
:caption: source/mouse.h

#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/physics/area2d.h"

/// The mouse on the bottom screen, a cushion on its head: moved with the D-pad or dragged with the stylus.
class Mouse : public Area2D
{
    DL_NODE(Mouse, Area2D)

public:
    /// How fast the D-pad moves it, in pixels per frame.
    fx12 speed = 3;

    void process() override
    {
        if (input::held("left"))
            position.x -= speed;
        if (input::held("right"))
            position.x += speed;
        const input::Touch &touch = input::touch();
        if (touch.held)
            position.x = touch.x; // the stylus is only ever on the bottom screen

        // Keep the whole mouse on screen: it is 48 pixels wide.
        if (position.x < 24)
            position.x = 24;
        if (position.x > 232)
            position.x = 232;
    }
};
```

`process()` runs on every frame, about 60 times a second. `input::held` is true for as long as the action's button
is down, so the mouse keeps moving by `speed` while you hold it. (`input::pressed` is true only on the first
frame, which suits a jump.) `speed` is an `fx12`, the type for numbers with a fraction from
[Your first scene](../getting-started/index.md), so 2.5 pixels a frame would work too.

`input::touch()` tells where the stylus is. It only works on the bottom screen, and both screens start at x 0,
so its x is also an x in the world and the mouse can go straight to it. The last lines stop the mouse at the
screen's edges.

Press F5 and move the mouse with the arrow keys, which stand in for the D-pad, or drag it on the bottom screen
with your own. It slides from edge to edge, with nothing to catch yet.

![The empty shelf on the top screen, and the mouse alone in the room below](images/one-world.png){.ds-screens}
