// The functions the engine gives every ink story. Items (docs/game-features-plan.md, F10b):
//
//     has_item("old_key")     true if the bag holds one
//     item_count("coin")      how many it holds
//     give_item("potion", 2)  adds; returns how many went in (an item's max, a full bag)
//     take_item("coin", 5)    takes; returns how many were taken
//
// with data/items.json's ids, on the bag the game names (DialogueRunner::useItemBag). Flags (F15):
//
//     get_flag("boss_beaten")     the flag's value (its start until set)
//     set_flag("boss_beaten", 1)  sets it
//     add_flag("smith_visits", 1) adds to it; returns the new value
//
// with data/flags.json's ids, on the game's one set of flags (DialogueRunner::useGameFlags). The build
// declares them (EXTERNAL) in every story (asset_pipeline/stories/story_sources.h) and checks the ids
// written as literals. Here because they join a story (story/) with a bag (items/) and flags (flags/),
// layers that don't include each other.

#pragma once

class AnyGameFlags;
class AnyItemBag;
class LoadedStory;

// Binds every function above in the story; its item functions use `bag` from now on. The story keeps
// the bag until it is unloaded, so the bag must live as long (a bag in the game's save data does).
// nullptr: the item functions are bound, but stop on the crash screen naming useItemBag when called.
void useItemBag(LoadedStory &story, AnyItemBag *bag);

// The flags every story's flag functions use, in every story at once (a game has one set): usually
// the GameFlags in its save data. nullptr: they stop on the crash screen naming useGameFlags when called.
void useGameFlags(AnyGameFlags *flags);
AnyGameFlags *gameFlags();
