# Monsters, items and flags

In Godot you'd keep a game's monsters in Resources, or in a JSON file the game parses when it
starts, and read them by name: `monsters["slime"]["hp"]`. duality reads the same kind of file, but
the build turns it into C++ before the game exists. Each file in `data/` becomes a set of typed
structs, so `tables::monsters::slime.hp` is a plain read from memory, and a misspelled monster or
column stops the build instead of the game. The cost is that every column needs a type, and every
id and column name must be a valid C++ name.

## A first table

The showcase's encounter scene (in `examples/showcase`) has three monsters. Its `data/monsters.json`
names the columns with their types, then lists the rows by id:

```json
{
  "columns": {"name": "text", "hp": "int", "loot": "weighted items"},
  "rows": {
    "slime": {"name": "Slime", "hp": 12, "loot": [["potion", 1], ["", 3]]},
    "bat": {"name": "Bat", "hp": 6, "loot": [["pebble", 2], ["", 2]]},
    "wolf": {"name": "Wolf", "hp": 30, "loot": [["potion", 3], ["old_key", 1]]}
  }
}
```

The types are `int`, `fx` (a decimal, kept to 1/4096 as the game's fixed-point numbers are), `bool`,
`text`, `tags`, and two that point into other tables, which we'll come to. A cell a row leaves out is
zero, empty or none, so a table can have columns that only a few rows use.

A script includes the generated header and reads rows by name, or walks them in order:

```cpp
#include "tables.h"

int hp = tables::monsters::slime.hp;
for (int i = 0; i < tables::monsters::count(); i++)
    total += tables::monsters::at(i).hp;
const tables::monsters::Row *bat = tables::monsters::find("bat");   // nullptr if there's none
```

`find()` compares the id's hash with every row in turn, which is fine when something happens (a
door opens, a save loads) but wasteful every frame. Read by name or keep the pointer instead. Each row
costs its fields plus 8 bytes, so a table of a hundred monsters is a few kilobytes of ROM.

That `loot` column is where tables start to work together.

## Tables that point at tables

A `ref TABLE` column holds one row of another table, written as its id and read as a pointer. A
`weighted TABLE` column holds several rows with whole-number weights, for anything drawn at random.
The showcase chains two of them: each area in `data/areas.json` has the monsters a step can meet,
and each monster has its loot.

```json
"meadow": {"name": "Meadow", "encounters": [["slime", 5], ["bat", 2], ["", 5]]}
```

An empty id is "nothing", so a step in the meadow meets a slime five times in twelve, a bat twice and
nothing five times. In code, `pick()` draws one row, or `nullptr` for nothing:

```cpp
const tables::monsters::Row *monster = tables::areas::meadow.encounters.pick();
if (monster)
    if (const tables::items::Row *drop = monster->loot.pick())
        report->format("A %s drops %s.", monster->name, drop->name);
```

The draws come from `Random::game()`, the game's own generator. It's seeded from the clock when the
game starts, and in a replay it's seeded the same way every run, so the replay meets the same
monsters each time. The weights are whole numbers for the same reason: the DS and the PC draw the
same rows from the same seed, with no rounding to differ.

The loot's `items` is a table with a special job.

## Items

`data/items.json` is an ordinary table whose first columns the engine reads: `name`, `description`,
`icon` (a frame of the icon sheet), `max` (the most of it one bag holds) and `tags`. Add your own
columns beside them, like the showcase's `heal`:

```json
"potion": {"name": "Potion", "description": "Heals 20.", "max": 9, "tags": ["consumable"], "heal": 20}
```

What the player carries is an `ItemBag<N>`, which holds up to N kinds of item with a count each.
It isn't a node. It lives in your save struct, next to the rest of the player's progress:

```cpp
struct SatchelSave
{
    ItemBag<3> items;
    GameFlags<4> flags;
};
DL_SAVE(SatchelSave, items, flags)
```

`add("potion")` returns how many went in, which is fewer than you asked for when the potions reach
their `max` or the bag has no room for another kind. `remove`, `count` and `has` do what they say.
`max` is the only rule the engine knows. Slots, weight limits, equipment and shops differ too much
between genres, so they stay in your game, using `tags` and your own columns.

A bag has no signals, because it isn't a node. Instead, `changes()` goes up by one whenever the bag
changes, and a view redraws when the number differs from the one it last drew. The editor's
Templates menu has an inventory view (Templates > Items > Inventory) that does this. It copies a
scene, its art and a script into your game, and from then on they're yours to restyle:

```cpp
inventory->useItemBag(satchelSave.items);
inventory->itemChosen.connect<&Hud::onItemChosen>(this);
```

That covers what the player holds. What the player has done needs one more table.

## Flags

A flag is progress the game reads later: "the boss is beaten", or "the player has asked the smith for
potions three times". `data/flags.json` lists them, with an optional `start` value each, and every
flag is a whole number, so one flag can be on or off or count.

`GameFlags<N>` holds them, and like the bag it belongs in the save struct. It stores only the flags
whose value differs from their start, so N is the most flags that can be changed at once, not the
number in the file. A game with two hundred flags, of which a player changes forty, needs about
`GameFlags<48>`. A full set stops the game with a message to raise N, because dropping a flag would
lose the player's progress without a trace.

```cpp
satchelSave.flags.add(tables::flags::potions_asked);        // a counter, now 1 more
if (satchelSave.flags.isSet(tables::flags::boss_beaten)) { ... }
```

Passing the generated row instead of a string means a misspelled flag fails to compile. Ink stories
read and write the same flags through `get_flag`, `set_flag` and `add_flag`, and items through
`give_item` and its relatives, so a conversation and your C++ code never keep two copies of one value.

## Saving it all

The bag and the flags save themselves as members of the `DL_SAVE` struct, so `save::store` and
`save::load` take care of them with the rest:

```cpp
save::store(satchelSave, "satchel");
```

Remember from {doc}`chapter 11 <../onboarding/input>` how a save stores each field under a number
made from its name, so version 2 of a game can still load version 1's saves? Items and flags work the
same way. A bag stores each item by the hash of its id, never by its place in `items.json`, so you
can add items, reorder them or delete one in an update, and old saves still load. A deleted item
drops out of the bag. Renaming an id is the one change that loses something, because the old name's
hash no longer matches any row, so an old save's bag forgets that item. Once your game has shipped,
treat ids like the save struct's field names, as part of its file format.

## What it costs

Everything here is fixed in size and allocated with the save struct, never during play:

- a table row: its fields plus 8 bytes, in ROM
- an `ItemBag<N>`: 16 bytes plus 8 for each of its N stacks
- a `GameFlags<N>`: a hash and a value for each flag that differs from its start

How the build turns the files into C++, and why the tables are structs rather than values looked up by
name, is on the internals page {doc}`Game data and saves <../internals/game-data>`.

## Try it

In `examples/showcase`, run `run pc encounter`. A takes a step in the current area and R changes
area; watch which monsters the meadow and the forest send. The replay
`replays/encounter_steps.txt` meets the same ones on every run. Then try the satchel scene: pick up
potions until the ninth refuses, save, pick up more, and load to get the saved bag back. Change a
weight in `data/areas.json` or add a column to `data/items.json`, build, and see it in the game.
