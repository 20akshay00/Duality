# Your first scene

We'll put a line of text on the DS's top screen and then make it move. You need duality
[installed](install.md), and it helps to have read the [key concepts](key-concepts.md).

## Make a game

Start the editor. If it opens a game you had open before, choose File > Project list. Then:

1. Press New game.
2. Type a name, such as `Hello DS`, and choose the folder your games go in.
3. Press Create.

The editor makes a folder called `hello_ds` and opens it with an empty scene.

![The editor: the scene tree on the left with the project's files below it, the scene in the middle, and the Inspector on the right](../../docs/media/editor.png)

The picture shows a larger game, but the panels are the same:

- the **Scene** panel, top left, has the open scene's tree;
- the **FileSystem** panel, below it, has the game's files;
- the middle shows the scene, drawn by the engine as the DS will draw it;
- the **Inspector**, on the right, has the properties of the node you've selected;
- the **Output** panel, at the bottom, has messages from the build and from your game.

## Add some text

1. In the Scene panel, press 2D scene. That makes the scene's first node.
2. Press Ctrl+A to add a child, and choose {doc}`Label <../reference/label>`.
3. In the Inspector, set the label's `text` to `Hello, DS!` and its `position` to 80, 90.
4. Press F5 to play. The editor first asks for the scene's name, so call it `hello`, and then whether the
   game starts in it. Say yes with Use hello.

If this is your first build, it compiles the whole engine and can take ten minutes or more. Later ones are
much quicker. Then the game opens in a window with both
screens:

![The two screens, with the text Hello, DS! on the top one](images/hello.png){.ds-screens}

Close the window, or press F8 in the editor, to stop the game.

## Make it move

1. Right-click the label in the Scene panel and choose Attach script.
2. Type `Drift` as the class name and press Create.

The editor writes `source/drift.h`, with an empty class, and opens it in your
[code editor](install.md#a-code-editor). Change the class to this, and leave the
lines above it as they are:

```{code-block} cpp
:caption: source/drift.h

/// A label that drifts to the right and comes back in on the left.
class Drift : public Label
{
    DL_NODE(Drift, Label)

public:
    /// How fast it moves, in pixels per frame.
    fx12 speed = 0.5;

    // Every frame.
    void process() override
    {
        position.x += speed;
        if (position.x > 256)
            position.x = 0;
    }
};
```

Save the file and press F5. The text drifts across the screen and starts again from the left when it has
gone.

`process()` runs once a frame, and a frame on the DS always takes the same time, so half a pixel per
frame is about 30 pixels a second. The screen is 256 pixels wide, which is why the text goes back to 0 after
that. The line `DL_NODE(Drift, Label)` tells duality the class's name and what it's based on, and every script
starts with one.

Select the label again and look at the Inspector. Your `speed` is there with the other properties, and its
comment is the tooltip. Set it to 2 and press F5 to see the text hurry.

## Look around

- While the game runs on the PC, F4 shows how much of the DS's memory and time it uses.
- With Restart on save ticked in the list beside the Play button, saving a script rebuilds the game running on the
  PC and restarts it in the scene it was in.
- F1 in the editor opens the class reference, the same text as this site's [reference](../reference/index.md).
- Ctrl+Shift+P finds any command by name.
- To see a finished game, open one of the folders in `examples/`. `examples/showcase` uses most of what duality
  can do.

These are the files in your game's folder:

| File | What it is |
|---|---|
| `project.json` | the game's name, title and start scene |
| `scenes/` | the scenes |
| `source/` | the scripts |
| `input.json` | names for what the buttons do |
| `icon.bmp` | the picture the DS shows beside the game's title |
| `Makefile`, `build.cmd`, `run.cmd` | for building without the editor |

Next, a whole game: [Falling Catch](../tutorial/index.md) takes five short chapters, and you've already done the
first few steps. If something here didn't work, see [When something goes wrong](troubleshooting.md).
