#include "duality/nodes/dialogue/story_functions.h"

#include "duality/core/assert.h"
#include "duality/flags/any_game_flags.h"
#include "duality/items/any_item_bag.h"
#include "duality/story/loaded_story.h"

#include "runner.h"

namespace {

using ink::runtime::value;

const char *textOf(const value &v) { return v.type == value::Type::String ? v.get<value::Type::String>() : ""; }
ink::int32_t numberOf(const value &v) { return v.type == value::Type::Int32 ? v.get<value::Type::Int32>() : 0; }
// A flag's value: a whole number, or a bool as 1 or 0 (`set_flag("boss_beaten", true)`).
ink::int32_t flagValueOf(const value &v)
{
    return v.type == value::Type::Bool ? ink::int32_t(v.get<value::Type::Bool>()) : numberOf(v);
}

constinit AnyGameFlags *gameFlags_ = nullptr; // useGameFlags'

AnyGameFlags &flagsFor(const LoadedStory &story, const char *function)
{
    if (!gameFlags_)
        DL_PANIC("story '%s' calls %s, but the game named no flags: call DialogueRunner::useGameFlags(progress.flags) "
                 "at start-up",
                 story.name(), function);
    return *gameFlags_;
}

uint32_t flagFor(const LoadedStory &story, const char *function, const char *id)
{
    const FlagDef *def = flags::find(id);
    if (!def)
        DL_PANIC("story '%s': %s(\"%s\"): no such flag in data/flags.json", story.name(), function, id);
    return def->hash;
}

// The story's bag and the item a call names; stops on the crash screen if either is missing.
AnyItemBag &bagFor(const LoadedStory &story, const char *function)
{
    if (!story.functionsContext())
        DL_PANIC("story '%s' calls %s, but has no bag: call useItemBag(bag) on its DialogueRunner", story.name(),
                 function);
    return *static_cast<AnyItemBag *>(story.functionsContext());
}

uint32_t itemFor(const LoadedStory &story, const char *function, const char *id)
{
    const ItemDef *def = items::find(id);
    if (!def)
        DL_PANIC("story '%s': %s(\"%s\"): no such item in data/items.json", story.name(), function, id);
    return def->hash;
}

// inkcpp hands a function taking (length, values) its arguments as they come off ink's stack: the
// last first, so give_item(item, count) arrives as {count, item}. (Its other form pops them inside
// a call's argument list, in an order C++ leaves open.) Not safe to run ahead: ink runs a line past
// its end looking for glue, and a give must happen once, when its line is reached. Counts return
// as ink::int32_t (int), the type inkcpp pushes: the ARM toolchain's std::int32_t is long.
void bindEngineFunctions(ink::runtime::runner_interface &runner, LoadedStory &story)
{
    LoadedStory *s = &story;
    runner.bind("has_item", [s](size_t, const value *args) -> bool {
        AnyItemBag &bag = bagFor(*s, "has_item");
        return bag.count(itemFor(*s, "has_item", textOf(args[0]))) > 0;
    });
    runner.bind("item_count", [s](size_t, const value *args) -> ink::int32_t {
        AnyItemBag &bag = bagFor(*s, "item_count");
        return bag.count(itemFor(*s, "item_count", textOf(args[0])));
    });
    runner.bind("give_item", [s](size_t, const value *args) -> ink::int32_t {
        AnyItemBag &bag = bagFor(*s, "give_item");
        return bag.add(itemFor(*s, "give_item", textOf(args[1])), numberOf(args[0]));
    });
    runner.bind("take_item", [s](size_t, const value *args) -> ink::int32_t {
        AnyItemBag &bag = bagFor(*s, "take_item");
        return bag.remove(itemFor(*s, "take_item", textOf(args[1])), numberOf(args[0]));
    });
    runner.bind("get_flag", [s](size_t, const value *args) -> ink::int32_t {
        return flagsFor(*s, "get_flag").get(flagFor(*s, "get_flag", textOf(args[0])));
    });
    runner.bind("set_flag", [s](size_t, const value *args) -> ink::int32_t {
        const ink::int32_t v = flagValueOf(args[0]);
        flagsFor(*s, "set_flag").set(flagFor(*s, "set_flag", textOf(args[1])), v);
        return v;
    });
    runner.bind("add_flag", [s](size_t, const value *args) -> ink::int32_t {
        return flagsFor(*s, "add_flag").add(flagFor(*s, "add_flag", textOf(args[1])), numberOf(args[0]));
    });
}

} // namespace

void useItemBag(LoadedStory &story, AnyItemBag *bag) { story.useFunctions(bindEngineFunctions, bag); }

void useGameFlags(AnyGameFlags *flags) { gameFlags_ = flags; }

AnyGameFlags *gameFlags() { return gameFlags_; }
