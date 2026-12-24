# One world, two screens

A Godot game draws into one viewport. The DS has two screens of 256x192 pixels, each drawn by its own
2D graphics engine with its own video memory (the course's [second chapter](../onboarding/screens.md)
shows how they're split). duality lets a scene cover both of them as one tall world. The top screen
is y 0 to 191, and the bottom screen starts at y 256. The 64 pixels in between stand for the hinge,
so a fruit falling down the world disappears for a moment and comes out on the bottom screen, as
if it had passed behind the hinge.

That's the default for every scene (its `layout` is Dual), so there's nothing to switch on. We only
have to put things at the right height.

## The two backgrounds

In the Scene panel, click 2D scene for the root node and rename it `Game` (double-click its name).
Add a child with Ctrl+A, pick {doc}`Background2D <../reference/background2d>` in the "Choose a
node type" window, and name it `Tree`. Its `texture` is `top`, chosen from the list or dragged onto
the field from the FileSystem panel. The tree's picture fills the top screen, because a
Background2D's top-left corner is at its node and the node is at (0, 0).

Add a second Background2D, `Meadow`, with the texture `bottom` and the position (0, 256). The canvas
shows nothing new. A Background2D's `screens` property says which screens may show it, and it starts
as Top. Each screen has its own video memory, so the image's tiles are copied to every screen it may
appear on, and duality wants you to say which ones instead of filling both screens' memory with
every image. Set `screens` to Bottom and the meadow appears under the hinge.

Press F5. The editor asks for the scene's name (call it `play`) and then whether the game starts in
it (Use play). The build turns the PNGs into tiles and palettes, and the game starts in the PC host,
or in melonDS if you picked it beside the Play button. Both screens show their pictures.

## A basket on actions

Godot names what the buttons do in its Input Map, and duality does the same. Open Project > Project
settings, go to the Input map tab, and add two actions, `left` on the Left button and `right` on
Right (type the name, press Add, then click the button's chip). They're saved in `input.json`.
Scripts ask for `left`, never for the button, so a player who wants A and Y for left and right
needs only a different `input.json`.

The basket will have to notice fruit landing in it, which is what an
{doc}`Area2D <../reference/area2d>` does, so it's an Area2D from the start. Add one under `Game`,
name it `Basket` and put it at (128, 402), near the bottom of the bottom screen. Its `shape` is Rect
with a `halfSize` of (12, 3), a thin strip as wide as the basket's opening. Then drag `basket.png`
from the FileSystem panel onto `Basket` in the Scene panel. The editor adds a
{doc}`Sprite2D <../reference/sprite2d>` child with that texture. Move the sprite to (0, 8), so the
rim of the picture sits on the strip, and set its `screens` to Bottom. Sprites start on the top
screen too, for the same reason as backgrounds: a sprite's pictures are copied to the memory of
each screen it may show on.

Right-click `Basket` and choose Attach script. Keep the class name `Basket` and press Create. The
editor writes `source/basket.h` with an empty class. Fill it in:

```cpp
#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/physics/area2d.h"

/// The basket on the bottom screen: moved with the D-pad or dragged with the stylus.
class Basket : public Area2D
{
    DL_NODE(Basket, Area2D)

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

        // Keep the whole basket on screen: it is 32 pixels wide.
        if (position.x < 16)
            position.x = 16;
        if (position.x > 240)
            position.x = 240;
    }
};
```

`input::held` is true on every frame the action's button is down; `input::pressed` would be true only
on the first. The stylus works only on the bottom screen, so `touch.x` is a pixel on it, and the
basket's x in the world is the same number because both screens start at x 0. Speed is an `fx12`,
the fixed point type from [Your first scene](../getting-started/index.md), so a speed of 2.5 pixels a
frame would work too.

Press F5 and move the basket with the arrow keys (the PC host's D-pad) or drag it with the mouse on
the bottom screen. It slides from edge to edge and stops at both. All it needs now is something to
catch.
