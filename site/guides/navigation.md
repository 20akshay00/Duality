# Enemies that find their way

An enemy that walks straight at the player gets stuck on the first wall. To go round it, the enemy needs to know
where it can walk and search that for a way through. In duality two nodes do this. A **region** knows which places
in the level are open, and an **agent**, one inside each enemy, asks the region for a path and follows it.

The region is a grid of square cells, each open or closed, with a floor height in 3D. A search over a grid is
whole-number work, which the DS is quick at, and the editor can show you every cell. Still, a search takes time. If
ten enemies spot the player at once, ten searches in one frame would make the game stutter, so the region puts them in
a queue and does a little each frame. The last enemy sets off a few frames late, and nobody notices.

A 2D level needs less setting up, so we'll start there.

## A chase on a tile map

The `chase` scene in `examples/showcase` is a room of walls seen from above, with a player and three enemies. To
set up the same in your own level:

1. Add a {doc}`NavigationRegion2D <../reference/navigationregion2d>` beside the level's
   {doc}`TileMapLayer <../reference/tilemaplayer>`, the node that shows the map, and set its `tileMap` to that layer.
2. Under each enemy, which is a {doc}`CharacterBody2D <../reference/characterbody2d>`, add a
   {doc}`NavigationAgent2D <../reference/navigationagent2d>`.
3. Set the agent's `speed` in pixels per second, and its `stoppingDistance`, how near is near enough.
4. If the enemy should always chase the player, set the agent's `targetNode` to the player.

In the scene file, the showcase's two kinds of node look like this:

```{code-block} json
:caption: examples/showcase/scenes/chase.scene.json

{ "name": "Navigation", "type": "NavigationRegion2D", "parent": ".", "props": { "tileMap": "../Level/Walls" } },
{ "name": "Agent", "type": "NavigationAgent2D", "parent": "Enemy1", "props": { "speed": 50, "stoppingDistance": 12 } }
```

Every tile with a collision shape on a layer in the region's `collisionMask` counts as a wall, and
every other tile is open, so in 2D there's nothing to bake. Select the region in the editor and the
blocked cells are tinted. Ctrl+click on the map to place a test start, Ctrl+click again for a goal,
and the editor runs the engine's own search between them and draws the cells it looked at, the path
and the corners it kept. You can drag both ends around to try other routes.

The agent does the walking for you. It finds a path, sets its body's `velocity` toward the next
corner at `speed` (pixels per second), and calls `moveAndSlide()`. When the target moves more than
`replanDistance` tiles away from where the path leads, it asks for a new path.

The showcase's enemies only chase a player they can see, and go home when they lose sight of it. So their script sets
the target, and the scene doesn't:

```{code-block} cpp
:caption: examples/showcase/source/chase.h

agent->targetNode = hero; // in chaseEnter(): the agent follows the node wherever it goes
agent->setTarget(post_);  // in returnEnter(): walk back to a position
```

That's all a top-down 2D level needs. A 3D level has floors at different heights, stairs and ledges,
so its grid needs more information than "wall or not".

## A 3D level

The example `examples/looktest` has two enemies chasing a wizard around a ruin, in its scene `play`. A
{doc}`NavigationRegion3D <../reference/navigationregion3d>` covers the ruin, which is 8 by 8 metres. The
region's position is the grid's corner with the lowest x and z. From there the grid runs `columns` cells along x
and `rows` along z, each `cellSize` metres square, so the look test's 32 by 32 cells of 0.25 m make 8 metres
each way. Rotation and scale are ignored.

The cells are worked out when you build the game, which is called **baking**, so the DS only loads the result.
For each cell, the build looks straight down its middle, and the first floor it finds that's no steeper than
`maxSlope` becomes the cell's floor. A cell is walkable when there's
`agentHeight` of room above that floor and no wall within `agentRadius` of the cell's middle. Two
neighbouring cells connect when their floors differ by at most `maxStep`, which is how stairs work
and a ledge doesn't. Only {doc}`StaticBody3D <../reference/staticbody3d>`s on the region's
`collisionMask` count. The build prints a line for each region, starting
`navigation play:Navigation: 32x32 cells`, and that line tells you the bake happened.

Match the agent's size to the enemy's body. The look test's walker has a capsule of radius 0.22 m,
and the region's `agentRadius` is 0.25 m. Drag the radius below and see what goes wrong:

<div data-widget="door-too-narrow">This demonstration needs JavaScript.</div>

With a small radius the cells beside the walls stay open, and the path cuts the door's corner
closer than the body can go. The body hits the wall and slides along it instead of following the
path. Somewhere above the body's radius the doorway's cells close, though the body would still fit,
and the enemy walks the long way round. Raise the radius further and no path is left at all. Set
`agentRadius` to the body's radius or a little more. The grid matters too, because the doorway is
measured in whole cells, so a `cellSize` near the agent's radius works well.

### Reading the grid in the editor

Select the region and the 3D view draws every cell as a small square on its floor:

- green: walkers and fliers can both use it
- yellow: walk only
- blue: fly only
- red: neither

A bar with the region's tools appears over the view. Its Bake button bakes the grid again from the
scene's bodies, which you need after changing a model. Ctrl+click twice places a test path as in
2D, and the Walk / Fly button picks which kind of enemy it is for.

The bake can't know your plans. It sees a doorway that a door will close later as open, and a ledge
you'd rather enemies kept off as fine. For those, turn on Paint, pick what the brush forces
(walk, fly, both or none, or erase to give the cells back to the bake) and its size, and drag over
the cells. Each stroke is one undoable step and is saved in the region's `overrides`, which the
build applies after the bake.

### Walkers and fliers

Each {doc}`NavigationAgent3D <../reference/navigationagent3d>` has a `mode`. A walker (`Walk`, the
default) stays on the floor, goes up the ramps and stairs the region allows, and falls by its own
`gravity`, because {doc}`CharacterBody3D <../reference/characterbody3d>` adds none. A flier (`Fly`)
heads for the region's `flyHeight` and keeps to it, crossing walls lower than that. The bake marks
each cell for both kinds, so one region serves both.

The look test shows the difference. The wizard can stand on a ledge 1.2 m high, which is far more
than the region's `maxStep` of 0.2 m, so the walker has to go round and up the steps. The wisp
flies at 2 m and goes straight over.

## When the level changes

In 2D, the region follows the tile map. If your game changes the map's tiles while it runs (see `changeableCells`
on {doc}`TileMapLayer <../reference/tilemaplayer>`), an agent whose way is walled up finds another, and one that had
no way tries again when a wall opens.

In 3D, only static bodies are baked, so the grid doesn't know about anything that moves or disappears while
the game runs. Put such bodies on a physics layer outside the region's `collisionMask`, so the bake
ignores them, and close their cells yourself with `setBlocked()`. The next search sees the change.

The look test's brambles do this. They cover the foot of the steps until the wizard burns them. Their
body is on layer 2, and the region bakes from layer 1, so the cells under them are closed when the
scene starts and opened when they burn. This is the part of their script that does it:

```{code-block} cpp
:caption: examples/looktest/source/bramble.h, shortened

void ready() override
{
    // The cells under the body's box, from its lowest corner to its highest.
    const Vector3 centre = body->globalPosition();
    const Vector3 half{body->halfSize.x, 0, body->halfSize.z};
    const int lo = navigation->cellAt(centre - half), hi = navigation->cellAt(centre + half);
    const NavigationHeightGrid &g = navigation->grid(NavigationMode3D::Walk);
    column = g.nodeX(lo), row = g.nodeY(lo);
    columns = g.nodeX(hi) - column + 1, rows = g.nodeY(hi) - row + 1;
    navigation->setBlocked(column, row, columns, rows, true);
}

// ... and once burned:
navigation->setBlocked(column, row, columns, rows, false);
```

Opening cells gives them back to what the bake found, so `setBlocked(..., false)` never opens a
real wall.

### Moving the body yourself

An agent that moves its body is fine until you want the enemy to do something else, like flinch
when hit or stand still to attack. Turn `drivesBody` off and the agent only says where it wants to
go. Your script reads `desiredVelocity()` (pixels or metres per frame, like the body's `velocity`)
and moves the body itself:

```{code-block} cpp
:caption: source/guard.h

void process() override
{
    velocity = agent->desiredVelocity() + knockBack;
    knockBack = knockBack * 0.8_fx;   // dies away over a few frames
    moveAndSlide();
}
```

The agent tells you how it went through two signals. `reached` fires once when it comes within
`stoppingDistance` of the target. `noPath` fires when there's no way there, or when the body got
stuck twice at the same place (it tries one new path after `stuckTime` without moving), and the
agent stops:

```{code-block} cpp
:caption: source/guard.h

void ready() override { agent->noPath.connect<&Guard::onNoPath>(this); }
void onNoPath() { brain.change(GuardState::Return); }   // give up and go home
```

## What it costs

A region spends at most `expansionsPerFrame` units of work a frame on its queue. A unit is one cell
the search expands, or one cell checked while the path is straightened into corners. In melonDS a
unit costs about 4.7 µs on average in the 2D chase and 4.4 µs in the 3D look test (not yet measured
on a DS), so the default budget of 200 keeps navigation under 1 ms of the 16.7 ms frame.

Choose a budget and set the enemies off:

<div data-widget="ten-enemies">This demonstration needs JavaScript.</div>

With a small budget each frame is cheap, but the requests queue up and the last enemies stand for
a second or more before moving. With a large one every path is found on the first frame or two, and
all that work lands in those frames, so a game that already uses most of its frame runs over and
the screen shows the previous picture again. On the widget's map, straightening the paths into
corners takes about four units in five, more than the searches themselves.

To see the cost in your own game, call `app::showFrameTimes(true)`. The overlay's last row,
`nav Xus Yu A/Bns`, shows the slowest navigation frame so far (X µs for Y units) and what a unit
cost on average (A) and at best (B), in nanoseconds. If enemies start too late, raise the region's
`expansionsPerFrame`. If the frame runs over, lower it, or shrink the grid with a larger
`cellSize`, since fewer cells means fewer to search.

Memory is small and fixed. A 2D grid takes one bit per tile, so a 64 by 64 tile map takes
512 bytes. A 3D grid takes 2 bytes of ROM and 1 byte of RAM per cell, so 64 by 64 cells take 8 KB
and 4 KB. All regions share one search memory of 16 bytes per cell of the largest region, with its
width rounded up to a power of two, so 64 by 64 cells take 64 KB. All of it is allocated when the region first
builds its grid, never during play.

How the search, the queue and the bake work inside, and why they were built that way, is on the
internals page {doc}`Physics, collision and navigation <../internals/physics>`.

### What it doesn't do

- One region has one agent radius. A larger enemy needs a second region with its own radius.
- Floors above each other, like a bridge over a path, aren't supported. The bake keeps the highest.
- Agents don't steer around each other. They bump into each other through physics.
- A path keeps at most 32 corners. A longer one is found again on the way.
- The 2D region is for top-down maps. A side-view level with gravity and jumps needs more than a
  path around walls.

## Try it

Open `examples/looktest` and play the `play` scene. Select the Navigation node to see its cells,
burn the brambles and watch the walker take the steps while the wisp floats over the ledge. To watch
the same run every time, build the PC version (`build pc`) and run the replay:

```{code-block} text
:caption: in examples/looktest

build\pc\looktest.exe --input replays\walk_up_the_steps.txt --print Wizard:position
```

For 2D, run `run chase` in `examples/showcase`, then select its Navigation node in the editor and
Ctrl+click two places on the map to see the path the enemies would take.
