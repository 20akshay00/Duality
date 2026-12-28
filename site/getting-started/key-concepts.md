# Key concepts

Every duality game is made of the same few parts: nodes, scenes, scripts and signals. We'll look at them in
Falling Catch, the game you make in the [first tutorial](../tutorial/index.md). Treasure falls from
a dragon's hoard, and you catch it in a mine cart.

![Falling Catch: a dragon on its hoard on the top screen, falling treasure, and a mine cart on the bottom screen](../tutorial/images/playing.png){.ds-screens}

## Nodes

A **node** is one part of a game that does one job. A {doc}`Sprite2D <../reference/sprite2d>` shows a
picture, a {doc}`Label <../reference/label>` shows a line of text, a {doc}`Timer <../reference/timer>` counts
down, and an {doc}`Area2D <../reference/area2d>` notices when something touches it. Each kind has
**properties** you can set, such as a sprite's `texture` or a node's `position`.

duality has about 80 kinds of node, and you make bigger things by putting them together. The cart is an
Area2D, which notices the treasure, with a Sprite2D inside it, which shows the cart.

## The scene tree

Nodes go inside other nodes, like files in folders. A node inside another is its **child**, and the whole
arrangement is a **tree**. This is Falling Catch, as the editor's Scene panel shows it:

:::{container} scene-tree
- ![](../../editor/icons/nodes/Node2D.png){.dl-icon} Game
  - ![](../../editor/icons/nodes/Background2D.png){.dl-icon} Cavern
  - ![](../../editor/icons/nodes/Background2D.png){.dl-icon} Mine
  - ![](../../editor/icons/nodes/Timer.png){.dl-icon} DropTimer
  - ![](../../editor/icons/nodes/Node2D.png){.dl-icon} Things
  - ![](../../editor/icons/nodes/Area2D.png){.dl-icon} Cart
    - ![](../../editor/icons/nodes/Sprite2D.png){.dl-icon} Sprite
  - ![](../../editor/icons/nodes/CanvasLayer.png){.dl-icon} Hud
    - ![](../../editor/icons/nodes/Label.png){.dl-icon} Best
    - ![](../../editor/icons/nodes/Label.png){.dl-icon} Score
    - ![](../../editor/icons/nodes/Label.png){.dl-icon} Lives
:::

A child follows its parent. Move `Cart` and its `Sprite` moves along, because the sprite's position is
measured from the cart. Remove `Cart` and its sprite goes with it.

## Scenes

A tree saved in a file is a **scene**. The tree above is the scene `play`, and the game's end screen
is another, `game_over`. A game shows one and then changes to the other.

A scene can also be a single thing you want many of. The treasure is a scene with two nodes:

:::{container} scene-tree
- ![](../../editor/icons/nodes/Area2D.png){.dl-icon} Treasure
  - ![](../../editor/icons/nodes/Sprite2D.png){.dl-icon} Sprite
:::

While you play, the game puts copies of it into the running tree, under `Things`. A copy is called an
**instance**. Change the treasure's picture once, in its scene, and every piece that falls has the new one.

## Scripts

A node does what its kind does and nothing more. To make it do something of your own, you attach a
**script**, a C++ class based on that kind of node. This is most of the treasure's:

```{code-block} cpp
:caption: source/falling.h

class Falling : public Area2D
{
    DL_NODE(Falling, Area2D)

public:
    /// How fast it falls, in pixels per frame.
    fx12 speed = 1;

    void process() override
    {
        position.y += speed;
        if (position.y > 448 + 16) // below the bottom screen
            queueFree();
    }
};
```

`Falling` is an Area2D that also has a `speed`. duality calls a script's functions at the right moments:
`ready()` once, when the node and its children are in place, and `process()` on every frame, about 60 times
a second. Here each frame moves the treasure down, and `queueFree()` removes it once it's off the screen.

Because `speed` is public and has a `///` comment, the editor shows it next to the built-in properties, so you
can try other speeds without touching the code. `fx12` is duality's type for numbers with a fraction, which
the DS can't handle as `float` (the DS course explains [why](../onboarding/machine.md#no-floats)).

## Signals

The cart has to tell the game about a catch, but it would be a poor cart that only worked in this one
game. So a node announces what happens to it with a **signal**, and doesn't care who listens. An Area2D sends
`areaEntered` when another area touches it, a Timer sends `timeout`, and a button sends one when it's pressed.

You connect a signal to a function in a script, usually in the editor's Signals tab. Falling Catch has two
connections like this:

| Node | Signal | Calls | What it does |
|---|---|---|---|
| `DropTimer` | `timeout` | `Game::dropSomething` | drops the next thing |
| `Cart` | `areaEntered` | `Game::caught` | adds to the score |

## Two screens

A scene covers both screens unless you say otherwise, as one tall world. The top screen shows y 0
to 191 and the bottom one starts at y 256. The gap stands for the hinge, so a falling coin passes behind it
and comes out below.

You can also give each screen a scene of its own, for example a 3D level above and a map below, and change one
while the other keeps running. The [second tutorial](../tutorial-3d/index.md) works that way.

That's enough to make something. Next, a first scene of your own.
