# Game data and saves

A game's fixed data lives in tables, `data/NAME.json`, compiled into typed C++ at build time. Its
changing state lives in a plain struct that the engine writes to a save file. Items and flags are
both: their kinds are rows of a table, and what the player holds or has done is a member of the save
struct. Every saved reference to a row is the hash of the row's id, so a later version of the game
can add, remove or reorder rows and still load old saves.

## Data tables

Each table is a file with `"columns"`, a name and type for each, and `"rows"`, an id and cells for
each. The types are `int`, `fx` (written as a decimal and kept to 1/4096), `bool`, `text`, `tags`,
`ref TABLE` (a row of another table, written as its id and read as a pointer), and `weighted TABLE`
(rows of another table with weights). A cell a row leaves out is zero, empty or none.

The build's tables run (`asset_pipeline/tables/tables_converter.h`) writes `build/tables/tables.h`,
which scripts include, and `tables.cpp`, which holds the rows. Each table becomes a namespace with a
`Row` struct and a constant per row, so `tables::monsters::slime.hp` is a load that the compiler
checks, and a misspelled row or column fails to compile. `find("bat")` and `find(hash)` look a row up
by a linear search over the hashes, meant for events and not every frame. A row costs its fields plus
8 bytes.

All tables share one header, so `ref` columns can point either way between tables. The tables run
is built as dltables, the same program as dlscene but linked without the game's sources: dlscene
knows the game's node types by linking their sources, and once those include `tables.h`, dlscene
could not be built before the header exists.

A `weighted` cell is a `WeightedRows<Row>` (`core/weighted_rows.h`), pairs of a row and a whole-number
weight. `pick()` draws one number below the total and walks the choices, in integers only, so the DS
and the PC draw the same rows from the same seed. `Random::game()` is the generator it uses, seeded
from the clock at start-up, and fixed in a replay so that a replay draws the same rows on every run.

## Items

`data/items.json` is a data table whose columns `name`, `description`, `icon`, `max` and `tags` fill
the engine's item kinds (`items/item_table.h`), and whose other columns are the game's own, such as a
price or a heal amount. `ItemBag<N>` (`items/item_bag.h`) holds up to N stacks of an item and a count,
in the order first added, with no heap. A bag is a member of the save struct and saves itself, by
item hash. An item gone from the table drops out of a bag when it loads. A bag costs 16 bytes plus 8 a
stack.

`max`, the most one bag holds, is the only rule the engine enforces. Slots, weight, grids, equipment
and shops vary by genre and stay with the game, carried by `tags` and the table's own columns. A bag
is not a node, so it has no signals. Its `changes()` counter goes up at every change, and a view
redraws when the counter differs from what it last drew. The inventory view is a template a game
copies in (`templates/items/`).

## Flags

Progress that the game reads later, such as "boss beaten" or "times the smith was visited", is a
flag. `data/flags.json` lists them, with an optional `start` column for each flag's value before the
game sets it. Every flag is a whole number, so a flag can be on or off or count. `GameFlags<N>`
(`flags/game_flags.h`) holds only the flags that differ from their start, as pairs of a hash and a
value, so a flag set back to its start frees its slot, and a save keeps working when a start value
changes. A full set stops the game rather than lose progress.

Ink stories read and write the same flags through functions, `get_flag`, `set_flag` and `add_flag`,
and items through `has_item`, `item_count`, `give_item` and `take_item`. The build declares these
functions in every story and checks names written as literals against the tables, reporting a miss
at its line in the story.

## Save data

A game lists the members of a plain struct to save with `DL_SAVE(Progress, best, musicOn, name)`
(`save/save.h`). Each member is written as a record named by the hash of its member's name. A record
with no matching member is skipped, a member with no record keeps its default, and arrays and strings
take what fits. A later version of the game may therefore add, remove, reorder or resize members and
still load older saves, in both directions. Types that save themselves, such as `ItemBag` and
`GameFlags`, store an array record.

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
