# Nodes, the type registry, properties and signals

A running game is a tree of nodes. `Node` holds a name, a parent and children, and the
lifecycle calls that a game overrides. The type registry gives C++ classes what scene files and the
editor need at run time: a name to construct a class by, and a list of the properties, signals and
methods that data may refer to. Signals connect nodes without either knowing the other's class.

## The tree

Each node stores its own links: a parent pointer, the first and last child, and the previous and
next sibling. A node's children form a doubly linked list starting at its first child. Adding or
removing a child changes a few pointers and never allocates, and every node costs the same memory
whatever its number of children. A `Node` is 40 bytes on the DS, counting the virtual table pointer,
the name, the five links, the tree it is in, a few flags, and the head of its incoming signal
connections.

A node never owns its children's memory. Whoever created a node keeps it alive: the scene memory for
a loaded scene, a `ScenePool` slot for a spawned instance, or a parent's member variable for a node
built in code. Destroying a node unlinks it and its subtree from the tree and frees nothing else.
`queueFree()` records the node and removes it at the end of the frame, when no node code is running.

A node's name is a pointer to a string that the node does not copy, normally a string literal or the
loaded scene's data. `findNode("Hud/Score")` follows a path of names (with `..` for the parent) and
returns `nullptr` when the path is missing. `getNode<T>(path)` is for nodes that must exist, and
stops the game with a message naming the node, the path, and the missing child or the wrong type.

## The lifecycle

The game overrides four calls:

| Call | When | Order |
|---|---|---|
| `onEnterTree()` | each time the node enters the tree | parents before children |
| `ready()` | once, the first time it enters | children before parents |
| `process()` | every frame while in the tree | parents before children |
| `onExitTree()` | each time it leaves | children before parents |

`onLidClosed()` and `onLidOpened()` run on every node when the lid closes and opens. A node gets its
global transform as it enters the tree, so `onEnterTree()` and `ready()` read the right position.

Engine classes do their own work in a second set of calls, `engineEnterTree()`, `engineProcess()`
and `engineExitTree()`, which run next to the game's (`engineProcess()` just before `process()`).
`Sprite2D` acquires its texture in `engineEnterTree()`, so a script that overrides `onEnterTree()`
and forgets to call the base class still gets a drawn sprite.

Before calling `process()`, `SceneTree` lists the nodes that run this frame (`processMode`,
[Pausing](frame.md#pausing)) in pre-order into frame memory, then walks
the list. A node added during the frame is not in the list and starts on the next frame, and a node
removed during the frame is skipped, so `addChild()` and `removeChild()` are safe anywhere in game
code. The lid notifications walk a list of every node, paused or not.

A base class destructor cannot call a subclass's override, because the subclass part is destroyed
first. A node destroyed while still in the tree therefore runs only `Node`'s empty `onExitTree()`,
and a subclass with cleanup to do (`Sprite2D` releasing its texture) also does it in its own
destructor.

## The type registry

C++ has no run-time reflection, but scenes are data: the loader reads the name `"Bow"` and must
construct a `Bow`, then set its `arrows`. Each node class therefore registers a `TypeInfo` holding
its name, a 32-bit ID, its base type, its size and alignment, a function that constructs it in given
memory, and its own tables of properties, signals and methods. Two macros declare it:

```cpp
// bow.h
class Bow : public Node2D
{
    DL_NODE(Bow, Node2D)      // first in the class: adds TYPE and type()
public:
    int arrows = 10;
    Signal<int> fired;
    fx12 draw() const;  void setDraw(fx12 d);
    void onHit(int damage);
};

// bow.cpp
DL_TYPE(Bow, DL_FIELD(arrows), DL_ACCESSOR(draw, draw, setDraw),
             DL_SIGNAL(fired), DL_METHOD(onHit));
```

`DL_TYPE` sorts its list into the three tables at compile time, so they are constant data in the ROM.
It also defines a static `Registrar` whose constructor links the type into a list before `main()`
runs, which is how the tests register themselves too. `registry::verify()`, run at start-up and by
the tests, stops on two types with the same name or ID, and on two properties with the same ID
visible on one type. Lookups by name or ID walk the list; they run while a scene loads, never per
frame.

IDs are FNV-1a hashes of the names, computed at compile time. Scene files on the DS store the 32-bit
IDs, so the loader compares integers and the ROM holds no property names it does not need.

`node.is<T>()` and `node.as<T>()` check a node's type against the chain of registered bases, because
the DS build disables C++'s own run-time type information. Each `TypeInfo` holds its chain from `Node`
down, built at compile time, and T's depth in it is known when compiling, so a check reads one entry
instead of walking the bases. The renderers make several checks per node per frame. A subclass that is
not registered still works, and reports its nearest registered ancestor.

## Properties

A property is a pair of plain functions, `get` and `set`, generated from a member pointer, plus a
type tag. The tag is deduced from the member's C++ type: `int`, `bool`, `fx12`, `Vector2`, `Color`,
`const char*`, an enum declared with `DL_ENUM`, and pointers to resources (textures, scenes, fonts,
sounds, meshes and materials) each map to one tag. `DL_ANGLE` marks an `int` as an angle, so the
editor shows degrees.

`DL_ACCESSOR` routes a property through a getter and a setter. A setter with side effects
(`Sprite2D::setTexture` acquires video memory) then behaves the same whether the loader, the editor or
game code sets the value. `DL_NODE` makes the registry entry a friend of the class, so a private
member can be a property.

`NodeRef<T>` is a property that holds a path to another node. The loader resolves every `NodeRef` in
a scene after building all its nodes and before any `ready()`, through `getNode<T>`, so a missing
node or one of the wrong type stops loading with a message. It does what `getNode<T>()` in `ready()`
would, with the path moved into the scene file where the editor can set it.

A `WeakNodeRef<T>` isn't a property. A script sets it to a node that may be freed, and it's empty from then on.
The references that aren't empty are in one linked list, and a node that one was set to keeps a flag in a spare
bit. A flagged node walks the list when it is freed or destroyed and empties the references to it. The
alternative was a serial number in every node for each reference to compare. That would have cost 4 bytes a node,
and a comparison with memory that may hold something else by then.

## Scripts

A game's classes are registered by the build, so a game writes no `DL_TYPE`. A script is one header
in `source/` with `DL_NODE` in its class. Before compiling, `dlscript` scans each header as text and
writes a generated `.cpp` holding the header's include and a `DL_TYPE` with:

- every public field, as `DL_AUTO_FIELD`
- every public `Signal`, as `DL_SIGNAL`
- every pair `T name() const` and `void setName(T)`, as `DL_AUTO_ACCESSOR`
- every public `void` method that is neither overloaded nor an override, as `DL_METHOD`

`DL_AUTO_FIELD` becomes a property only if the compiler finds the member's type can be one, and is
left out otherwise (a `const` field, or a type with no tag). A class that has a hand-written
`DL_TYPE` is skipped. The generated file is an ordinary game source, so the DS code is the same as a
hand-written `DL_TYPE`. Engine classes keep hand-written ones.

dlscript also writes `DL_ENUM` for each enum declared at file scope in the header, so a field of
that type is a property whose values the editor names.

### State machines

A script's states (an enemy's guard, chase and return, a menu's open windows) are an enum and a
`StateMachine<Class, Enum>` member. **Each state's code is in methods named after the state:** for
`Chase`, `chaseEnter()`, `chaseProcess()` and `chaseExit()`, the state's name with a small first
letter and then the part. dlscript finds them by these names and writes the machine's table, so
nothing is listed by hand. Each method is optional, may be private, and is `void` with no arguments.

```cpp
enum class EnemyState { Guard, Chase, Return };

class Enemy : public CharacterBody2D
{
    DL_NODE(Enemy, CharacterBody2D)

public:
    /// What it is doing. The scene file picks the state it starts in.
    StateMachine<Enemy, EnemyState> brain;
    void process() override { brain.process(*this); }

private:
    void guardProcess() { if (seesPlayer()) brain.change(EnemyState::Chase); }
    void chaseEnter() { agent->targetNode = hero; }
    void chaseProcess() { if (lostPlayer()) brain.change(EnemyState::Return); }
};
```

A name that is nearly right stops the build with the name it expected: `ChaseEnter` or
`chase_enter` is an error ("the name must be exactly chaseEnter"), and `chaseUpdate` a warning.
`change()` waits for the next `brain.process(*this)`, so a state's code never stops halfway. A
third argument, `StateMachine<Camp, CampWindow, 3>`, makes a stack of up to 3 states for menus
over menus: `push()` and `pop()`. The member is a property: the scene file and the inspector pick
the starting state, and a replay's `--print Enemy:brain` reads the current one. The full rules are
on the StateMachine page of the editor's Docs.

## Signals

A signal is a typed member, `Signal<Args...>`, that calls its handlers when the owner emits it:

```cpp
fruit->caught.connect<&Catcher::onCaught>(this);   // Catcher::onCaught(Fruit &)
caught.emit(*this);
```

A handler is a member function of a node, or a free function. Each connection is a 32-byte record
taken from one fixed pool of `DL_CONNECTIONS` records (256 unless the game sets it), and a full pool
stops the game. The record holds the target node and a small function, generated per handler by a
template, that casts the target back and calls the method. There is no heap allocation and no
`std::function`.

Each record sits in two lists, the signal's outgoing list and the target node's incoming one.
Destroying either the signal (with the node that holds it) or the target removes the record, so an
emit never reaches a destroyed node. Handlers run in the order they were connected. A handler
connected during an emit is first called by the next emit, and one disconnected during an emit is
marked and removed when the outermost emit returns.

Scene files list connections as `(from, signal, to, method)`. They go through the registry's
`DL_SIGNAL` and `DL_METHOD` tables, and each argument list is identified by the address of one object
per list in the program, so the converter and the loader compare signatures with a pointer
comparison. A scene connection needs exactly matching arguments; the converter reports a mismatch as
`signal fired(int) and method onTouched(Emitter&) must take the same arguments`. Code connections may
rely on C++ conversions, such as a handler taking `Node&` for a `Signal<Fruit&>`.

## Documentation

The registry carries no documentation text, so none of it reaches the ROM. The `///` comment above a
type or member is the documentation: `dldoc` reads the headers with libclang and writes
`docs.json`, and the converter writes the registry itself as `registry.json`. The editor's
inspector tooltips, its add-node dialog and this site's reference all read those two files. The test
`every_registered_engine_member_has_a_doc` fails when a registered engine member has no `///`
comment.

## Decisions

**The tree is intrusive.** Links stored in each node make adding and removing children constant-time
and allocation-free, and give a fixed memory cost per node. A child array per node was rejected because it allocates when it grows, which gameplay code may not do, and a fixed-size
array would cap the number of children or waste memory on leaves.

**Registration by macros.** The two macros cost one line per member and keep the tables constant
data. C++'s own type information was rejected because the DS build disables it and it has no
property data anyway. C++26 reflection would remove the macros, but the DS compiler does not have it.

**The build writes a script's `DL_TYPE`.** Scripts are plain C++ at native speed in one file each.
Writing C++ scripts as a header, a `.cpp` and a member list was rejected as too much ceremony per
class. A scripting language was rejected on speed, because Lua measured about 100 times slower per
node. Nim matched C++'s speed and is kept on a branch as the fallback.

**Typed signals over a fixed pool.** The compiler checks every code connection, and an emit is a loop
of indirect calls. Godot's model, calling a method by name with dynamically typed arguments, was
rejected because every emit would look the method up at run time and a wrong argument would show only
when it ran. The pool bounds memory at the cost of a limit a large game may have to raise.

**Engine work in separate calls.** Engine classes use `engineEnterTree()`, `engineProcess()` and
`engineExitTree()`, so a script never has to remember to call the base class. Putting the engine's
work in `onEnterTree()` and `process()` was rejected because every script overriding them would have
to call the base class, and a forgotten call breaks the node without an error.

## Folders

- `duality/nodes/object/`: `Node`, the registry and its macros, `Signal`, `NodeRef`
- `duality/nodes/tree/scene_tree.*`: the lifecycle calls, the per-frame list, `queueFree()`
- `duality/core/hash.h`: the name hashes
- `duality/asset_pipeline/source_code/`: the script scanner and the `///` extractor
- `tools/dlscript/`, `tools/dldoc/`: the programs that run them
