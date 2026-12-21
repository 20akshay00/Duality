// ink's item functions (docs/game-features-plan.md, F10b): a story calls
//
//     has_item("old_key")     true if the bag holds one
//     item_count("coin")      how many it holds
//     give_item("potion", 2)  adds; returns how many went in (an item's max, a full bag)
//     take_item("coin", 5)    takes; returns how many were taken
//
// with data/items.json's ids, on the bag the game names (DialogueRunner::useItemBag). The build declares
// them (EXTERNAL) in every story (asset_pipeline/stories/story_sources.h) and checks the ids written
// as literals. Here because they join a story (story/) and a bag (items/), two layers that don't
// include each other.

#pragma once

class AnyItemBag;
class LoadedStory;

// The story's item functions use `bag` from now on; the story keeps it until it is unloaded, so
// the bag must live as long (a bag in the game's save data does). nullptr: the functions are
// bound, but stop on the crash screen naming useItemBag when called.
void useItemBag(LoadedStory &story, AnyItemBag *bag);
