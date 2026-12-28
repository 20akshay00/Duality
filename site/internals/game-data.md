# Game data and saves

A game's fixed data lives in tables, `data/NAME.json`, compiled into typed C++ at build time. Its
changing state lives in a plain struct that the engine writes to a save file. Items and flags are
both: their kinds are rows of a table, and what the player holds or has done is a member of the save
struct. Every saved reference to a row is the hash of the row's id, so a later version of the game
can add, remove or reorder rows and still load old saves.

## Data tables

Each table is a file with `"columns"` and `"rows"`. The guide [Monsters, items and
flags](../guides/game-data.md) gives the column types, shows how scripts use tables, items and flags, and
says what each costs.

The build's tables run (`asset_pipeline/tables/tables_converter.h`) writes `build/tables/tables.h`,
which scripts include, and `tables.cpp`, which holds the rows. Each table becomes a namespace with a
`Row` struct and a constant per row, so `tables::monsters::slime.hp` is a load that the compiler
checks, and a misspelled row or column fails to compile. `find("bat")` and `find(hash)` search
the hashes in order.

All tables share one header, so `ref` columns can point either way between tables. The tables run
is built as dltables, the same program as dlscene but linked without the game's sources: dlscene
knows the game's node types by linking their sources, and once those include `tables.h`, dlscene
could not be built before the header exists.

A `weighted` cell is a `WeightedRows<Row>` (`core/weighted_rows.h`), pairs of a row and a whole-number
weight. `pick()` draws one number below the total and walks the choices, in integers only, so the DS
and the PC draw the same rows from the same seed. It draws from
`Random::game()`.

## Items

`data/items.json` is a data table whose columns `name`, `description`, `icon`, `max` and `tags` fill
the engine's item kinds (`items/item_table.h`), and whose other columns are the game's own, such as a
price or a heal amount. `ItemBag<N>` (`items/item_bag.h`) holds up to N stacks of an item and a count,
in the order first added, with no heap. A bag is a member of the save struct and saves itself, by
item hash. `max` is the only rule the engine enforces. A bag is not a node, so it has no signals, and a
view watches its `changes()` counter instead. The inventory view is a template a game
copies in (`templates/items/`).

## Flags

`data/flags.json` lists the game's flags, whole numbers that record progress. `GameFlags<N>`
(`flags/game_flags.h`) holds only the flags that differ from their start, as pairs of a hash and a
value, so a flag set back to its start frees its slot, and a save keeps working when a start value
changes.

Ink stories read and write the same flags and items through
[functions](../guides/conversations.md#the-story-and-the-game) that every story has. The build declares these
functions in every story and checks names written as literals against the tables, reporting a miss
at its line in the story.

## Save data

The guide [Saving the game](../guides/saving.md) shows how a game uses it.

A game lists the members of a plain struct to save with `DL_SAVE(Progress, best, musicOn, name)`
(`save/save.h`). Each member is written as a record named by the hash of its member's name. A record
with no matching member is skipped, a member with no record keeps its default, and arrays and strings
take what fits. A later version of the game may therefore add, remove, reorder or resize members and
still load older saves, in both directions. Types that save themselves, such as `ItemBag`,
`GameFlags`, and `MapChanges` ([Maps that change](rendering-2d.md#maps-that-change)), store an array record.

The file lives on the SD card: the DSi's own slot, a flashcart's card on a DS, or a folder on the PC.
A store writes `save.tmp`, renames `save.sav` to `save.bak` and `save.tmp` to `save.sav`, and removes
`save.bak`. A load takes the first of those three whose checksum is right, so one complete save is on
the card whenever the power goes. A store blocks, so a game stores at a quiet moment. Nothing in
saving panics on a bad card. The results say what happened, and the struct keeps its values unless a
load succeeds.

`save::exists` and `save::copy` work on a slot without its struct, for a title screen's Continue and for
save slots. They check the file's header, checksum and record sizes, so a damaged file doesn't count as
a save. A copy is written with the same renames as a store.

## Decisions

**Typed structs for tables.** A field read is a load the compiler checks. Named values looked up at
run time were rejected for that reason. The cost is that columns are declared with types, and row
ids, column names and table names must be C++ identifiers.

**Rows saved by hash.** Reordering, adding or removing rows keeps saves working. The build refuses
two ids that hash alike, or one that hashes to 0.

**Flags are not ink variables.** Ink calls functions, so each value has one copy, in the game's save
data, and nothing has to be kept in step between the story and the C++ code.

## Folders

- `duality/save/`: `DL_SAVE`, records, the card
- `duality/items/`: item kinds, `ItemBag`, `AnyItemBag`
- `duality/flags/`: the flag table and `GameFlags`
- `duality/core/weighted_rows.h`, `core/random.h`: weighted draws and the game's generator
- `duality/asset_pipeline/tables/`: data tables into `tables.h`, run by dltables
- `duality/asset_pipeline/stories/`: the item and flag functions declared and checked in stories
- `duality/nodes/dialogue/story_functions.h`: those functions bound to a story
- `templates/items/`: the inventory view
