# Coming from Godot

duality borrows [Godot](https://godotengine.org)'s way of building games: a tree of nodes, scenes you can
instance, signals, and an editor with the same panels. Many node types have the same names and properties, so
what you know about `Sprite2D`, `Area2D` or `CharacterBody3D` mostly holds. It shares no code with Godot and
can't open Godot projects.

The differences come from C++ and from the DS.

## The same idea, written differently

Names use `camelCase`, and scripts are C++ classes.

| In Godot | In duality |
|---|---|
| `func _ready()`, `func _process(delta)` | `void ready() override`, `void process() override` |
| `@export var speed = 2.0` | `fx12 speed = 2;`, public, with a `///` comment |
| `@export var sprite: Sprite2D` | `NodeRef<Sprite2D> sprite;` |
| `$Hud/Score` | `getNode<Label>("Hud/Score")` |
| `area as Falling` | `area.as<Falling>()` |
| `signal fired(count)` | `Signal<int> fired;` |
| `timer.timeout.connect(_on_timeout)` | `timer->timeout.connect<&Game::onTimeout>(this);` |
| `await anim.animation_finished` | `co_await anim->animationFinished;` in a [coroutine](../reference/coroutines.md) |
| `Input.is_action_pressed("left")` | `input::held("left")` |
| `Input.is_action_just_pressed("jump")` | `input::pressed("jump")` |
| `create_tween().tween_property(...)` | `createTween().tweenProperty(...)` |
| `queue_free()` | `queueFree()` |
| `VisibleOnScreenNotifier2D` | [the same](../reference/visibleonscreennotifier2d.md), with a `size` centred on the node instead of a `rect` |
| `if is_instance_valid(target)` | `if (target)`, with a [`WeakNodeRef<Enemy> target;`](../reference/weaknoderef.md) |
| `@export var bullet: PackedScene` | `ScenePool<Bullet> bullets;`, public, with a `///` comment |
| `add_child(bullet.instantiate())` | `bullets.spawn(*this)` |
| `move_toward(x, 0, 0.1)`, `clamp(x, 0, 9)`, `lerp(a, b, 0.5)` | `moveToward(x, 0, 0.1)`, `clamp(x, 0, 9)`, `lerp(a, b, 0.5)`, and [more](../reference/maths-functions.md) |
| `a.distance_to(b)`, `a.direction_to(b)` | `a.distanceTo(b)`, `a.directionTo(b)` |
| `Geometry2D`, `Geometry3D` | [`geometry2d::`](../reference/geometry2d.md) and [`geometry3d::`](../reference/geometry3d.md), with fewer functions |

## What works differently

**There is no `delta`.** The DS draws 59.83 frames a second, always, so speeds are in pixels (or metres) per
frame. A game with too much to do slows down.

**Numbers with a fraction are `fx12`.** The DS has no hardware for `float`, so adding two takes 56 cycles where
`fx12` takes 2. `fx12` is a fixed point number in steps of 1/4096. The course shows
[what that means, and what each operation costs](../onboarding/machine.md#no-floats).

**Instances come from a pool.** A script's `ScenePool` is a scene you choose in the Inspector, and `spawn()`
makes an instance of it and adds it to the tree. The pool uses the memory of freed instances again, so an instance
can't have a pool of its own. The first tutorial [uses two](../tutorial/falling.md#dropping-them).

**There are two screens.** A scene covers both, or each screen has a scene of its own. A sprite or background
says which screens it may appear on, because each screen has [its own video memory](../onboarding/screens.md).

**`modulate` can run out.** The DS tints a sprite by copying its colours into one of 16 places per screen. Many
sprites with one tint are cheap, and many different tints [don't
fit](../onboarding/colour.md#tints-are-palette-copies).

**`zIndex` orders sprites freely, and layers only as a whole.** A sprite can't be in front of one part of a
background layer and behind another part of it. The course covers [layering](../onboarding/layers.md).

**Navigation uses a grid.** `NavigationRegion2D` and `NavigationRegion3D` hold square cells in place of a
navigation mesh, and paths are found a few at a time from a queue. The guide shows
[how to set one up](../guides/navigation.md).

**A 3D level's light is baked.** The DS has four directional lights and no lamps, so light and shadow go into the
textures, [in Blender](../guides/baked-3d-art.md).

**Video memory is planned.** A project chooses how the DS's 656 KB are shared between 2D and 3D, with a
[VRAM recipe](../onboarding/vram.md#recipes).

## What isn't there

- Shaders. The DS can change a layer's settings on every line of the screen, and nodes such as
  {doc}`WaveEffect <../reference/waveeffect>` and {doc}`PerspectiveEffect <../reference/perspectiveeffect>` use that.
- Rigid bodies. {doc}`CharacterBody2D <../reference/characterbody2d>`,
  {doc}`CharacterBody3D <../reference/characterbody3d>`, static bodies and areas are there.
- A tile map editor. A {doc}`TileMapLayer <../reference/tilemaplayer>` shows maps made in
  [Tiled](https://www.mapeditor.org).
- Custom Resources. [Data tables](../guides/game-data.md) hold a game's monsters, items and levels.

To get going, [install duality](install.md) and make [your first scene](index.md).
