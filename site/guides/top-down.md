# A game seen from above

In a platformer the ground is under the character's feet and everything falls towards it. Seen from above, the ground
is the whole screen, and the character walks up and down as well as left and right. The same nodes do both, with a few
settings changed.

The finished example is in `examples/garden` in the duality folder. The knight from [Toy
Theatre](../tutorial-scrolling/index.md) walks through a garden with hedges, a pond, and three trees. Open it with
File > Open project and press Play, or follow the steps with your own pictures.

![Two moments in the garden: the knight in front of a tree, and behind it, half covered by its leaves](media/garden-front-behind.png)

## The ground

The garden is a tile map made in Tiled, like [the stage in Toy Theatre](../tutorial-scrolling/stage.md). Its hedge and
water tiles have a collision rectangle in the tile set, so they are walls. Grass and paths have none.

Show the map with a {doc}`TileMapLayer <../reference/tilemaplayer>`.

## Walking

The character is a {doc}`CharacterBody2D <../reference/characterbody2d>`, and two things about it differ from a
platformer:

- Its `upDirection` is (0, 0). No direction is up any more, so nothing counts as a floor, and every solid thing is a
  wall to slide along.
- Its script adds no gravity.

The project has four actions, `left`, `right`, `up`, and `down`, in the Input map tab of Project > Project settings.
The script `source/walker.h` turns them into a direction:

```{code-block} cpp
:caption: source/walker.h

void process() override
{
    velocity = input::vector("left", "right", "up", "down") * speed;
    moveAndSlide();
}
```

`input::vector` gives a direction of length 1 at most. Without that, someone who walks right and down at once would be
1.4 times as fast as someone who walks straight.

The shape covers the knight's feet and nothing else, a rectangle 12 pixels wide and 8 high. The head may then overlap
the hedge above, which looks right from this angle, and narrow gaps are easier to walk through. Put the body where the
feet are, and move its Sprite2D up, here by 11 pixels.

## Facing the way you walk

The knight's picture is a sheet with a row for each way to face, and three frames in a row: standing, one foot
forward, and the other foot forward.

![Nine frames in three rows: the knight from the front, from behind, and from the side](media/garden-knight.png)

There is no row for left. The script mirrors the one that faces right. After `moveAndSlide()` it chooses the frame:

```{code-block} cpp
:caption: source/walker.h, in process()

if (velocity.x != 0)
{
    facing_ = Side;
    sprite->scale.x = velocity.x < 0 ? -1 : 1; // drawn facing right, mirrored to face left
}
else if (velocity.y != 0)
    facing_ = velocity.y < 0 ? Up : Down;

const bool walking = velocity.x != 0 || velocity.y != 0;
steps_ = walking ? steps_ + 1 : 0;
constexpr int WALK[] = {1, 0, 2, 0}; // one foot, standing, the other foot, standing
sprite->frame = facing_ * 3 + (walking ? WALK[steps_ / 8 % 4] : 0);
```

`Facing` numbers the rows from the top, so `facing_ * 3` is the first frame of the right one:

```{code-block} cpp
:caption: source/walker.h, at the end of the class

private:
    enum Facing { Down, Up, Side }; // the rows of art/knight.png
    Facing facing_ = Down;
    int steps_ = 0;
```

When nothing is held, `facing_` keeps its value, and the knight goes on looking the way of the last step. The guide to
[pictures](art.md#several-frames-in-one-picture) explains how a sheet is cut into frames.

## In front of a tree and behind it

A tree covers a knight who stands behind it, and a knight in front covers the tree. So the order in which they are
drawn has to change with every step. Whoever is lower on the screen is nearer to you, and is drawn on top.

1. Add a Node2D called `Things` and turn on its `ySortEnabled`.
2. Put the knight and the trees in it, as its children.

`Things` now draws its children by their `position`, the lowest last. This compares the right points because each
position is at the bottom of the picture: the knight's feet, and the foot of the trunk. The tree is a scene of its
own, a {doc}`StaticBody2D <../reference/staticbody2d>` as small as the trunk with a Sprite2D moved up by 26 pixels.

If a node's position is somewhere else, for example in the middle of its picture, set its `ySortOrigin` to how many
pixels its foot is below that.

## The camera

A {doc}`Camera2D <../reference/camera2d>` inside the knight follows every step. Its `screens` is Top, and its limits
are the edges of the map, 0, 0, 384, and 256, so it stops there and never shows what is outside.

The bottom screen is empty in the example. A map or the things you carry would go well there, and [Menus and
touch](menus-and-touch.md) is a place to begin.
