# A stage made of tiles

The stage is three screens wide, and painting a picture of that size would be slow work, and slower to change. So
it's put together from **tiles**, small square pictures used over and over. Here they are 16 pixels a side, and this
is all of them:

![The 24 tiles: boards, bricks, a curtain and the dark of the trapdoor in the first row, a green hill in the second and grey rock in the third](images/tiles.png)

Tiles suit the DS as well. Its screens are built from 8x8 tiles in hardware, so a level that repeats a few of them
takes little video memory (the course shows [how](../onboarding/backgrounds.md)).

## Mark what's solid

A tile set can also say which tiles are solid. In the starter they are all marked except the two
kinds of board, which are yours to do:

1. Open `maps/tiles.tsj` in Tiled.
2. Select the first tile, the edge of the boards.
3. Open the Tile Collision Editor, from the toolbar or from View > Views and Toolbars.
4. Choose Insert Rectangle and draw one over the tile. In the Properties panel, set its X and Y to 0 and its Width and
   Height to 16, so that it covers the tile exactly.
5. Do the same for the second tile, the boards below the edge, and save.

The two dark tiles at the end of the first row stay unmarked. They're the hole under the trapdoor, and the knight has
to be able to fall in.

## Draw the level

We'll begin with one screen of the stage. It's 256 by 192 pixels, which makes 16 by 12 tiles.

1. In Tiled, choose File > New > New Map.
2. Set the tile layer format to CSV, the map size to Fixed, 16 wide and 12 high, and the tile size to 16 by 16.
3. Save it as `stage.tmj` in your project's `maps` folder. In the save window, choose the JSON map format, since duality
   doesn't read `.tmx` files.
4. Choose Map > Add External Tileset and pick `tiles.tsj`.
5. Rename the layer, from Tile Layer 1 to `Ground`.

Now pick tiles in the Tilesets panel and paint with the Stamp Brush. Tiled shows the column and row under the mouse at the
bottom of its window, and both count from 0:

| What | Columns | Rows |
|---|---|---|
| the edge of the boards | 0 to 11, and 15 | 10 |
| the boards below | 0 to 11, and 15 | 11 |
| the trapdoor's hole, with the brown edge above | 12 to 14 | 10 and 11 |
| the curtain, with its gold hem at the bottom | 0 | 0 to 9 |
| the green hill | 6 to 8 | 8 and 9 |

The hill has a pale cardboard edge, so its left, middle, and right tiles differ. You can drag over all six
in the Tilesets panel and stamp them at once.

Save the map. Later, whenever you save it in Tiled, the next Play has the change.

## Put it on the screen

In duality's editor:

1. Click 2D scene in the Scene panel, and rename the root to `Theatre`.
2. Add a {doc}`Background2D <../reference/background2d>` called `Backdrop`. Set its `texture` to `backdrop`, its
   `layer` to Back, and its `zIndex` to -2.
3. Add a {doc}`TileMapLayer <../reference/tilemaplayer>` called `Stage`. Set its `map` to `stage/Ground`, which
   is the layer `Ground` of the map `stage`, and its `layer` to Front.

The DS has two picture layers for each screen, here called Front and Back. The backdrop takes one and the
stage the other, and both are now in use on the top screen. A lower `zIndex` is drawn further back. The backdrop gets -2 so that
there's room between it and the stage for scenery at -1.

Press F5 and save the scene as `play` when the editor asks. Don't call it `stage`. The build turns every map into a
scene with the map's name, so that one is taken.

![The stage: a red curtain, wooden boards with a dark gap in them, and a green hill, in front of a night sky with a paper moon](images/stage.png){.ds-screens}

An empty stage needs an actor.
