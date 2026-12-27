# Physics, collision and navigation

Duality has no physics engine of its own and vendors none. It has collision shapes, a per-tree
physics server that reports overlaps and answers queries, and kinematic bodies that a script moves
and that stop or slide against solid things. Characters can push each other and stand on each other, but
there are no rigid bodies and no joints.
Path finding runs on grids, built from tile maps in 2D and baked from the level's static bodies in 3D.
All of it is integer maths, so the PC tests predict the DS bit for bit.

## Collision objects and the server

`CollisionObject2D` (`nodes/2d/physics/collision_object2d.h`) holds its shape inline, with no
child shape node: a circle, a rectangle, a capsule, a convex polygon of up to 8 points, or a world
boundary, the infinite line through the node with everything beyond it solid. The node's global
position, rotation and scale apply. `layer` and `mask` are bit sets, and A is told about B when
`A.mask & B.layer`. `oneWay` makes a platform that blocks only motions arriving from the side its
"up" faces.

Each `SceneTree` owns a `PhysicsServer` (`nodes/servers/physics_server.h`) and a `PhysicsServer3D`.
The overlap pass runs once a frame after propagation. Every `Area2D` is tested against every other
object it may touch, the server keeps the overlapping pairs, and it emits the difference from the last frame:
first the pairs that ended (`areaExited`, `bodyExited`), then the pairs that began. The order follows
when objects entered the tree, so it is the same on the DS and the PC. An object that leaves the tree
tells the objects that detected it at once.

In 2D the pass finds its candidates by sort and sweep on x. The server keeps the objects in a
second list ordered by their bounding box's left edge and re-sorts it by insertion each frame, which
is cheap since things move little between frames (an object out of place is put back with a walk
from the list's head). Each object is then
paired only with the objects after it whose left edge lies within its right edge. The pairs found are
sorted back into registration order, so the signals come in the same order as when every detector was
tested against every object. The list lives in the objects, so it needs no capacity of its own. Both lists
are singly linked, one pointer each, because a busy scene already fills its 64 KB of scene memory on
the PC host (pointers of 8 bytes); taking an object out walks from a list's head, which is rare. In the platformer's crowd replay (12 detecting moths) the physics stage fell from
711 to 522 µs in the worst second (melonDS). A grid of cells was the alternative; it needs a cell
size to tune and storage per cell, and the scenes the DS holds have tens of objects, not thousands.

A pair whose bounding boxes are apart on an axis skips the exact test. In 3D a mesh's triangles whose
stored planes both ends of a capsule are farther from than its radius are skipped as well, before the
triangle is placed in the world. A 3D object keeps its world shape (corners, normals, a mesh's inverse
placing) while its `transformStamp()` and its shape's fields stay the same; a 2D shape is rebuilt every
frame, as it is a few multiplies. In the wizard's casting replay the 3D pass fell from 114 to 26 µs a
frame (melonDS).

Queries can run at any time, `process()` included. `raycast` finds the first body, or area if asked,
along a segment, and `castShape` moves a shape in a straight line and reports the first contact. They
see objects where the last overlap pass left them, except characters that `moveAndCollide` moved since,
which are seen where they are now. Tile map layers are registered too, and a query tests only the
cells under its path, so a level of thousands of tiles costs a few cells per move.

`bodiesInCircle`, `bodiesInBox` and `bodiesAtPoint`, their `areas...` forms, and `bodiesInSphere` and
`areasInSphere` in 3D write what overlaps a shape to the caller's array and return the full count, as
`nodesInGroup` does. They walk every object, reject by bounding box, and use the overlap pass's exact
test, so touching an edge doesn't count. Results come in registration order.

## Tiles that areas detect

A tile shape with the bool property `area` in Tiled (or on a tile that has it) blocks nothing. Bodies
pass, rays and shape casts hit it only when they ask for areas, and `NavigationRegion2D` leaves its cell
open. After the pairs, the overlap pass looks at the cells under each `Area2D` whose `mask` shares a bit
with the layer's `collisionLayer`, and tests the area's exact shape against each area shape until one
overlaps. The area keeps one bit per tile map layer, and `tilesEntered` and `tilesExited` report a
change of that bit. `tilesTouched` walks the cells again when a script asks which ones.

Only areas with a connection to one of the two signals are looked at. On a streamed map the pass reads
no chunk that isn't loaded. Where part of an area lies over missing chunks and the rest touches
nothing, the last answer stands. An area that a pause holds hears nothing, as for bodies, and is told of
any difference when it runs again.

In melonDS, 8 listening areas of 16x16 pixels add about 0.1 ms to the pass. Eight areas as large as the
screen over 192 solid tiles, the worst case since none of them stops early, add 0.9 ms. The scan compares a
cell with the last tile found to have no area shape before it looks up anything else, which took that case
down from 4.5 ms. `tilesTouched` costs about 18 µs a touched tile. With 32 bodies in the scene, `bodiesInCircle`
takes 0.1 to 0.17 ms, and a `ShapeCast2D` across the screen 0.55 ms against a `RayCast2D`'s 0.52 ms.

## One primitive

Every 2D cast reduces to one test (`core/math/geometry/point_cast.h`). Moving shape A against shape
B equals moving A's centre against B grown by A, the Minkowski sum, and for circles and unturned
rectangles that sum is always a box with rounded corners. `castPoint` intersects a point's motion
with such a box: slabs for the outer box with times as exact 64-bit fractions, then a flat face or a
quadratic against the quarter circle at a corner, solved with the hardware square root at 1/64 px.
Turned rectangles, capsules and polygons go through convex polygons (`convex_polygon.h`). A motion
that starts inside or on a surface is blocked only when it goes further in, which lets bodies slide
along and leave surfaces. A motion must be under 512 px and a radius under 256 px, and both are
asserted.

3D uses the same idea (`core/math/geometry/rounded_core.h`). Each shape is a convex core grown by a
radius: a sphere is a point, a capsule a segment, a box its 8 corners, a triangle its 3. Moving A
against B tests A's core against B's core grown by both radii, feature by feature: faces are linear
tests, and edges and corners quadratic ones. Only spheres and capsules may move. Fixed shapes may be
any of those, plus convex hulls, mesh triangles and a world boundary plane. A body whose shape cannot
move refuses `moveAndCollide` with an error.

## Bodies

`PhysicsBody2D` adds `moveAndCollide(motion)`, which moves the body until it touches something and
returns the contact. `StaticBody2D` stays put. `CharacterBody2D` has `velocity` in pixels per frame,
an up direction and a maximum floor angle (45°), and `moveAndSlide()` makes at most 4 moves, each
time sliding the velocity and the rest of the motion along the surface it hit. It then reports
`isOnFloor()`, `isOnWall()` and `isOnCeiling()`. Only bodies block a body, and areas only report
bodies. While a script moves one body, the others count as fixed. `RayCast2D` asks its
question when first read in a frame and keeps the answer for the rest of it. `ShapeCast2D` does the same
with `castShape` and a shape of its own.

The 3D nodes mirror the 2D ones in `nodes/3d/physics/`, in metres. A level's collision comes from its
model. A glTF node whose name ends in `-col` is drawn and collides, and one ending in `-colonly` only
collides. The converter files the mesh's triangles into a grid of cells
on the X/Z plane, sized to hold about 8 triangles a cell, and a query tests only the cells under its
path.

## Moving platforms

A `StaticBody2D` that a tween, a path, an animation, or a script moves carries the `CharacterBody2D`s
standing on it and pushes those in its way. `PhysicsServer::carryCharacters` does both at the end of
`SceneTree::propagate()`. By then everything has moved for the frame, and the cameras and the overlap pass
still follow, so the picture, the view, and the areas all see a rider where its platform took it.

The pass compares each static body with the shape the last overlap pass left. The two centres and "up"
vectors give the body's motion and turn, so static bodies store nothing for it. For that reason a static body
that calls `moveAndCollide` itself is seen at its new place only after the next pass. `MovedBody::turn`
divides by the old vector's squared length, which cancels the rounding from one frame to the next. A rounded
sine and cosine would pull a rider towards the pivot.

`moveAndSlide` remembers the static body that was its floor. The pass moves the character by the floor's
motion at its feet, with a shape cast that slides along walls. On a turning floor it then sets the character
down on the surface again, since the corner of a box touches at another point than the feet. For the bodies
that aren't its floor, the pass casts the character along the motion as the mover sees it, and moves it out
along the normal of the contact. The same cast handles one-way platforms. `crushed()` is true when something
solid stopped either move and the character is more than a quarter of a pixel inside the mover.

A character is carried only in a frame in which it called `moveAndSlide`, so one that climbs a ladder or
follows an animation stays where its script puts it. One that its parent moved, or that the script placed
elsewhere after its move, isn't carried either. A mover that goes more than 16 pixels in a frame has jumped to
a new place and moves nobody. Tile map layers carry nobody.

In melonDS the pass adds 0.64 ms to the worst second of the showcase's `lifts` scene, where five bodies move
and five characters ride, stand, or are pushed. That is about 0.13 ms a character, close to what its own
`moveAndSlide` costs.

In 3D, `PhysicsServer3D::carryCharacters` follows the same rules for `StaticBody3D` and `CharacterBody3D`, with
the push-out of `moveAndSlide` in place of the casts. A mover pushes a character along the path the character
takes as the mover sees it, in steps of half the character's radius, so a fast door can't pass through it. A
rider is carried by the centre of its round end on the floor. That point keeps its distance to a floor that
tilts, so the rider needs no setting down afterwards. A rider on a turntable goes round with it and keeps
facing the same way, because a script usually sets where a character looks. `Basis::carriedTo` rounds a turn
once, as `MovedBody::turn` does in 2D. `crushed()` needs 2 cm inside the mover, and a move of more than 1 metre
in a frame is a jump to a new place.

In melonDS the 3D pass costs about 1.1 ms in the worst second of the showcase's `hoists` scene, with five moving
bodies and five characters, or 0.22 ms a character. It adds 1.5 ms to propagation and takes 0.4 ms off the
overlap pass, which finds the moved shapes already computed.

## Pushing

A `CharacterBody2D` with a `pushStrength` pushes the ones with a `weight` that `moveAndSlide` runs into
sideways, or in any direction in a top-down game. The pushed one moves at the share strength / weight of the
pusher's speed, up to all of it. If it runs into another with a weight, the two weights add up, and so on for at
most four in a row. `pushAlong` moves the row from its far end and returns how far each one went. The pusher
then moves only into the room that was made, so it never overlaps a crate that a wall stops.

A character with a weight also carries what stands on it. Unlike a static body it moves at any point in the
frame, when it is pushed, falls, or runs its own script. So a rider remembers where its crate was when it last
stood on it, and `PhysicsServer::follow` moves it by the difference, once at the start of its `moveAndSlide` and
once in `carryCharacters`. That pass settles a crate before the ones on top of it, and a whole stack rides a lift
in the same frame. While a crate is pushed or carried, those standing on it don't block it, since they follow.

In melonDS, 16 crates cost about 4.1 ms a frame in all, or 0.26 ms each, with 12 of them in three stacks on a
moving lift and four pushed in a row. Most of that is their own `moveAndSlide`. Pushing adds 36 bytes to every
`CharacterBody2D` on the DS (580 to 616).

## Navigation

The guide [Enemies that find their way](../guides/navigation.md) covers what a game sets up, and what the
search costs in time and memory.

`core/navigation/` is plain integer C++. `NavigationGrid` holds one bit a cell, with 8 neighbours,
costs of 10 and 14, and no cutting of corners. `PathSearch` is A* with a binary heap. Its
`step(budget)` gives the same path however the work is split over frames. `StringPull` then turns
the cells into straight runs. `NavigationQueue` serves the requests of a region's agents
in order within a budget of `expansionsPerFrame`. All regions share one search memory. It is allocated
when a region builds its grid on its first frame and only grows when a larger map loads.

`NavigationRegion2D` builds its grid from a `TileMapLayer`, where a tile whose shape is on a layer in
`collisionMask` blocks. `NavigationAgent2D` steers its parent `CharacterBody2D` and plans again when
the target moves.

On a map that changes ([Maps that change](rendering-2d.md#maps-that-change)), the region updates the changed
cells' bits and counts the walls added and opened. An agent that sees a new wall checks the rest of its path
with `lineOpen` and plans again if the wall crosses it. An agent stopped because no path leads to its target
sets out again when a wall opens, and emits `noPath` only the first time. An agent with a path ignores
openings, since every dug tile would otherwise make every agent search again. A search under way continues
over the changed grid and its path is checked at the end, because starting over would never finish in a game
that changes a cell each frame.

In 3D, `NavigationHeightGrid` stores a height and flags for each cell, and a
walker may step at most `maxStepUnits` between neighbours while a flier ignores heights. The 3D grid
is baked at build time by asking the engine's own physics about the scene's static bodies: a ray down
for the floor, a capsule for room to stand, and a ball for room to fly. The bake goes into the ROM,
and a region copies only the flags to RAM. The PC host and the editor bake from the live tree
instead.

`PathSearch::step` runs from ITCM as 32-bit ARM code, with everything it calls inlined, and the
grid's rows are a power of two apart, so a cell's x and y come from a mask and a shift. The ARM9 has
no divide instruction, and division had been a fifth of the cost.

## Decisions

**No physics engine.** Box2D and Chipmunk use floating point, which the DS has no unit for, and the
PC tests predict the DS bit for bit only in fixed point. Their core is a constraint solver for
stacking and joints, which platformers, top-down games and brick-breakers do not use. Static and
kinematic bodies cover them. The cost is that there are no rigid bodies.

**Every static body that moves is a platform.** Godot has a separate `AnimatableBody2D` for bodies that carry.
Here a lift needs no other node type or setting, since a body that stays still costs one comparison a frame.
The cost is that a door made of a `StaticBody2D` pushes a character in its way, which a game avoids with the
layers.

**Crates are characters.** A `PushableBody2D` node was planned, with gravity, friction and bounce of its own. It
would have repeated falling, slopes, riding and being crushed, and an enemy or a second player could not have
been pushed. So `CharacterBody2D` has `weight` and `pushStrength`, and the engine does only what scripts can't do
well, which is to move two bodies together. What makes a crate a crate is a short script in the editor's
templates (`templates/crates/`). The cost is that a game copies that script, and later fixes to the template
don't reach the copy. Blocks that move by whole cells are a template too: a tween moves them, and an engine push
would leave them between cells.

**Riders move after the platforms.** Godot carries a character inside its own `move_and_slide`. Tweens run
after `process()` here, so a rider moved that way would be drawn one step of the platform behind, inside a
rising lift and above a sinking one. The separate pass has no such lag, and the order of the nodes in the tree
doesn't matter. The cost is that a rider's subtree is propagated twice.

**No handles between nodes and the server.** Godot's nodes push their state to the server through
RIDs, so the server can run on another thread. Duality's server reads the nodes directly, which
keeps one copy of each shape in the DS's 4 MB of RAM. See [decisions](decisions.md).

**Only spheres and capsules move in 3D.** Moving boxes and hulls need vertex-face and edge-edge
contacts between two polyhedra, which the grown-core test does not cover yet. They are left for
later.

**One signal per tile map layer.** `tilesEntered` could report each cell, but a wide area moving over
water would then send dozens of signals a frame. It reports the layer once, and `tilesTouched` lists the
cells for a script that needs them. The cost is that an area moving from spikes straight into water of
the same layer hears nothing new, so a game that must tell those apart puts them on two layers or asks
`tilesTouched` each frame.

**Only listening areas look at tiles.** A coin on a level's layer would otherwise read the cells under it
every frame for nothing, and far from the camera it would read a streamed map's chunks from the card.
The cost is that `tilesExited` comes from where the map was last loaded.

**The bake asks the engine's physics.** The 3D bake runs the engine's own queries against the
scene's static bodies, so it sees shapes and meshes exactly as the game's bodies do. Recast is
credited for the ideas. The cost is a build step per scene with a region: the build loads that scene
into a tree in editor mode, with the models' collision meshes.

## Folders

- `duality/core/math/geometry/`: casts, convex polygons, grown cores, collision meshes
- `duality/nodes/servers/physics_server.*`, `physics_server3d.*`: the overlap pass and the queries
- `duality/nodes/2d/physics/`, `nodes/3d/physics/`: collision objects, areas, bodies, ray casts
- `templates/crates/`: the crate and the grid block a game copies in
- `duality/core/navigation/`: grids, the search, string pulling, the queue
- `duality/nodes/2d/navigation/`, `nodes/3d/navigation/`: regions and agents
- `duality/asset_pipeline/navigation/`: the 3D bake
