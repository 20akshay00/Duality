// The vendored inkcpp (third_party/inkcpp) as the engine builds it: plays a real story compiled by
// inklecate and dlstory (tests/data/dialogue; tools/test.mk compiles the .bin), stops on the crash
// screen when a fixed limit is exceeded, and allocates nothing while a story plays.

#include "duality/render/text/markup_codes.h"
#include "tests/check.h"

#include "runner.h"
#include "story.h"
#include "globals.h"
#include "choice.h"
#include "snapshot.h"
#include "third_party/inkcpp/inkcpp/string_block.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <new>
#include <string>
#include <vector>

// Every heap allocation in the test program, counted by replacing the global operator new and
// operator delete (a program may define its own; the linker then uses them everywhere).
namespace {

std::size_t heapAllocations = 0;

void *allocate(std::size_t size)
{
    heapAllocations++;
    if (void *block = std::malloc(size == 0 ? 1 : size))
        return block;
    throw std::bad_alloc();
}

} // namespace

void *operator new(std::size_t size) { return allocate(size); }
void *operator new[](std::size_t size) { return allocate(size); }
void operator delete(void *pointer) noexcept { std::free(pointer); }
void operator delete[](void *pointer) noexcept { std::free(pointer); }
void operator delete(void *pointer, std::size_t) noexcept { std::free(pointer); }
void operator delete[](void *pointer, std::size_t) noexcept { std::free(pointer); }

namespace {

std::vector<unsigned char> readStory(const char *name)
{
    std::string path = std::string("build/tests/dialogue/") + name + ".bin";
    std::ifstream file(path, std::ios::binary);
    CHECK(file.good());
    return std::vector<unsigned char>(std::istreambuf_iterator<char>(file), {});
}

std::unique_ptr<ink::runtime::story> loadStory(const std::vector<unsigned char> &data)
{
    // freeOnDestroy false: the vector owns the bytes.
    return std::unique_ptr<ink::runtime::story>(ink::runtime::story::from_binary(data.data(), data.size(), false));
}

// The next line without the newline ink ends it with.
std::string nextLine(ink::runtime::runner &runner)
{
    std::string line = runner->getline_alloc();
    while (!line.empty() && (line.back() == '\n' || line.back() == ' '))
        line.pop_back();
    return line;
}

std::vector<std::string> tags(ink::runtime::runner &runner)
{
    std::vector<std::string> result;
    for (std::size_t i = 0; i < runner->num_tags(); i++)
        result.push_back(runner->get_tag(i));
    return result;
}

} // namespace

TEST(inkcpp_plays_a_story_with_tags_choices_and_variables)
{
    std::vector<unsigned char> data = readStory("familiar");
    auto story = loadStory(data);
    ink::runtime::globals globals = story->new_globals();
    ink::runtime::runner runner = story->new_runner(globals);

    CHECK(nextLine(runner) == "The tower is cold. A candle gutters on the desk.");
    CHECK(tags(runner) == std::vector<std::string>{"speaker:narrator"});
    CHECK(nextLine(runner) == "Ah. You're the new familiar.");
    CHECK((tags(runner) == std::vector<std::string>{"speaker:wizard", "portrait:neutral"}));
    CHECK(!runner->can_continue());
    // The lantern choice is hidden: has_lantern is false.
    CHECK(runner->num_choices() == 2);
    CHECK(std::string(runner->get_choice(0)->text()) == "Bow politely.");

    runner->choose(0); // trust 2
    CHECK(nextLine(runner) == "Manners! How rare.");
    CHECK(nextLine(runner) == "I need three things from the cellar: salt, a toad, and silence.");
    CHECK(nextLine(runner) == "Take your time."); // trust >= 2
    CHECK(runner->num_choices() == 4);
    CHECK(std::string(runner->get_choice(2)->text()) == "Look for a lantern first.");

    runner->choose(2); // has_lantern, back to the tower
    CHECK(nextLine(runner) == "You find a brass lantern under the stairs.");
    CHECK(nextLine(runner) == "The wizard looks up again."); // the second visit
    CHECK(nextLine(runner) == "Ah. You're the new familiar.");
    // "Bow politely." was a one-time choice (*): Hiss and the lantern are left.
    CHECK(runner->num_choices() == 2);
    CHECK(std::string(runner->get_choice(1)->text()) == "Offer the lantern.");

    runner->choose(1); // trust 7
    CHECK(nextLine(runner) == "Oh, you found it!");
    while (runner->can_continue())
        nextLine(runner);
    CHECK(runner->num_choices() == 3); // the lantern errand is gone
    CHECK(std::string(runner->get_choice(2)->text()) == "Go to the cellar.");

    runner->choose(2);
    CHECK(nextLine(runner) == "The cellar smells of damp stone and old spells.");
    CHECK(nextLine(runner) == "Trust: 7. Visits: 2.");
    CHECK(!runner->can_continue());
    CHECK(runner->num_choices() == 0);

    auto trust = globals->get<int32_t>("trust");
    CHECK(trust.has_value() && trust.value() == 7);
    CHECK(globals->set<int32_t>("trust", 1));
    CHECK(globals->get<int32_t>("trust").value() == 1);
}

// The limits are fixed: DL_INK_CHOICES is 16 by default. Twenty choices stop with inkcpp's message.
TEST(inkcpp_stops_when_a_fixed_limit_is_full)
{
    std::vector<unsigned char> data = readStory("too_many_choices");
    auto story = loadStory(data);
    ink::runtime::runner runner = story->new_runner();
    CHECK_PANICS(while (runner->can_continue()) runner->getline_alloc());
}

// The engine allows no heap allocation during gameplay. With config.h's limits fixed and the strings
// in their own block (string_block.h), all of the runtime's storage is made with the story's globals
// and runner; reading lines and making choices then allocates nothing.
TEST(inkcpp_allocates_nothing_while_a_story_plays)
{
    std::vector<unsigned char> data = readStory("familiar");
    auto story = loadStory(data);
    ink::runtime::globals globals = story->new_globals();
    ink::runtime::runner runner = story->new_runner(globals);
    nextLine(runner);
    nextLine(runner);
    runner->choose(0);

    std::size_t allocationsBefore = heapAllocations;
    // Ask about the toad thirty times: each round is two lines and a choice, back to the same place.
    // (strcmp, not std::string: a long std::string would itself allocate.)
    bool toadEachTime = true;
    for (int round = 0; round < 30; round++)
    {
        while (runner->can_continue())
            runner->getline_alloc();
        toadEachTime = toadEachTime && std::strcmp(runner->get_choice(0)->text(), "Ask about the toad.") == 0;
        runner->choose(0);
    }
    CHECK(heapAllocations == allocationsBefore);
    CHECK(toadEachTime);
}

// A story that comes back to a hub forever must not grow inkcpp's storage: before fix/stack-growth
// (third_party/inkcpp/FORK.md) each of hub_loop.ink's patterns left entries behind on every choice,
// until a fixed limit stopped the game. Peaks late in a long play must not pass those early on,
// and the story must still count its rounds right (the global survives the clean-up).
TEST(inkcpp_storage_stays_level_in_a_story_that_loops)
{
    std::vector<unsigned char> data = readStory("hub_loop");
    auto story = loadStory(data);
    ink::runtime::globals globals = story->new_globals();
    ink::runtime::runner runner = story->new_runner(globals);

    enum { RuntimeStack, ReferenceStack, GlobalVariables, Kinds };
    int earlyPeak[Kinds] = {};
    int latePeak[Kinds] = {};
    bool roundsCounted = true;
    for (int round = 0; round < 1000; round++)
    {
        bool sawRound = false;
        while (runner->can_continue())
        {
            std::string line = nextLine(runner);
            if (line.rfind("Round ", 0) == 0)
            {
                sawRound = true;
                roundsCounted = roundsCounted && line == "Round " + std::to_string(round) + ".";
            }
        }
        roundsCounted = roundsCounted && sawRound;

        auto used = runner->statistics();
        int sizes[Kinds] = {used.runtime_stack.size, used.runtime_ref_stack.size,
                            globals->statistics().variables.size};
        int *peak = round < 100 ? earlyPeak : round >= 900 ? latePeak : nullptr;
        for (int kind = 0; peak && kind < Kinds; kind++)
            peak[kind] = sizes[kind] > peak[kind] ? sizes[kind] : peak[kind];

        runner->choose(round % runner->num_choices());
    }
    CHECK(roundsCounted);
    CHECK(latePeak[RuntimeStack] <= earlyPeak[RuntimeStack]);
    CHECK(latePeak[ReferenceStack] <= earlyPeak[ReferenceStack]);
    CHECK(latePeak[GlobalVariables] <= earlyPeak[GlobalVariables]);
}

// `->-> target` returns from the tunnel and then diverts, as in inkle's runtime: at the target there
// is no tunnel left, so a `->->` there is an error. inkcpp once started a new tunnel instead, which
// left a frame behind each time (and returned quietly from that `->->`).
TEST(inkcpp_tunnel_onwards_leaves_no_tunnel)
{
    std::vector<unsigned char> data = readStory("tunnel_onwards");
    auto story = loadStory(data);
    ink::runtime::runner runner = story->new_runner();
    CHECK(nextLine(runner) == "In t.");
    // (The error comes while fetching "In u.": the runner reads past a line's end to look for glue.)
    CHECK_PANICS(while (runner->can_continue()) runner->getline_alloc());
}

namespace {

// A play-through of familiar.ink as "line #tag #tag" strings, choosing (round % choices) each time.
// `steps` 0 fetches each line whole; otherwise in slices of that many instructions, counted in
// `slices`.
std::vector<std::string> playFamiliar(ink::runtime::runner &runner, uint32_t steps, int *slices = nullptr)
{
    std::vector<std::string> played;
    for (int round = 0; round < 6; round++)
    {
        while (runner->can_continue())
        {
            const char *line = nullptr;
            if (steps == 0)
                line = runner->getline_alloc();
            else
                while (!(line = runner->getline_alloc_steps(steps)))
                    if (slices)
                        (*slices)++;
            std::string entry = line;
            for (const std::string &tag : tags(runner))
                entry += " #" + tag;
            played.push_back(entry);
        }
        if (runner->num_choices() == 0)
            break;
        played.push_back("choose " + std::string(runner->get_choice(round % runner->num_choices())->text()));
        runner->choose(round % runner->num_choices());
    }
    return played;
}

} // namespace

// duality: a line fetched in slices (getline_alloc_steps) is the same line, with the same tags, as
// one fetched whole, however small the slices.
TEST(inkcpp_line_fetched_in_slices_matches_a_whole_fetch)
{
    std::vector<unsigned char> data = readStory("familiar");
    auto story = loadStory(data);
    ink::runtime::runner whole = story->new_runner();
    std::vector<std::string> expected = playFamiliar(whole, 0);
    CHECK(expected.size() > 10);
    for (uint32_t steps : {1u, 3u, 50u})
    {
        ink::runtime::runner sliced = story->new_runner();
        int slices = 0;
        CHECK(playFamiliar(sliced, steps, &slices) == expected);
        CHECK(slices > 0 || steps > 3); // small slices really stopped half way
    }
}

// duality: a save written into the game's own buffer (snapshot_into) allocates nothing, refuses a
// buffer that is too small with the size it needs, and plays on from where it was saved.
TEST(inkcpp_snapshot_into_a_buffer_restores_the_story)
{
    std::vector<unsigned char> data = readStory("familiar");
    auto story = loadStory(data);
    ink::runtime::globals globals = story->new_globals();
    ink::runtime::runner runner = story->new_runner(globals);
    nextLine(runner);
    nextLine(runner);
    runner->choose(2 % runner->num_choices());
    nextLine(runner);
    CHECK(globals->set<int32_t>("trust", 5));

    static unsigned char buffer[4096];
    std::memset(buffer, 0xAB, sizeof buffer);
    std::size_t allocationsBefore = heapAllocations;
    std::size_t needed = globals->snapshot_into(buffer, 16);
    CHECK(needed > 16 && needed < sizeof buffer);
    CHECK(buffer[0] == 0xAB); // too small: nothing written
    std::size_t length = globals->snapshot_into(buffer, sizeof buffer);
    CHECK(length == needed);
    CHECK(heapAllocations == allocationsBefore);
    std::printf("  ink save of familiar.ink: %d bytes (PC; 8-byte size_t in its header)\n", int(length));

    std::vector<std::string> rest = playFamiliar(runner, 0);

    std::unique_ptr<ink::runtime::snapshot> saved(ink::runtime::snapshot::from_binary(buffer, length, false));
    ink::runtime::globals restoredGlobals = story->new_globals_from_snapshot(*saved);
    ink::runtime::runner restored = story->new_runner_from_snapshot(*saved, restoredGlobals);
    CHECK(restoredGlobals->get<int32_t>("trust").value() == 5);
    CHECK(playFamiliar(restored, 0) == rest);
}

// The block a story's strings live in: first fit, freed out of order, free neighbours merged.
TEST(inkcpp_string_block_reuses_and_merges_freed_room)
{
    using ink::runtime::internal::string_block;
    auto block = std::make_unique<string_block>();
    constexpr unsigned int capacity = string_block::capacity();

    // Fill the block with 60-byte strings (a 4-byte header each: 64 bytes).
    std::vector<char *> strings;
    while (char *text = block->allocate(60))
        strings.push_back(text);
    CHECK(strings.size() == capacity / 64);
    CHECK(block->bytes_in_use() == capacity);

    // Freeing two neighbours makes room for one string of their combined size, not more.
    block->release(strings[3]);
    block->release(strings[4]);
    CHECK(block->allocate(128 - 4 + 1) == nullptr);
    char *joined = block->allocate(128 - 4);
    CHECK(joined == strings[3]);

    // Freed out of order, everything merges back into one free chunk.
    for (std::size_t i = 0; i < strings.size(); i++)
        if (i != 3 && i != 4)
            block->release(strings[i]);
    block->release(joined);
    CHECK(block->bytes_in_use() == 0);
    CHECK(block->peak_bytes_in_use() == capacity);
    CHECK(block->allocate(capacity - 4) != nullptr);
}

// dlstory bakes RichTextLabel markup in a story's text (asset_pipeline/fonts/markup_baker.h); a tag's
// text stays as written, brackets and all.
TEST(dlstory_bakes_markup_in_text_but_not_in_tags)
{
    std::vector<unsigned char> data = readStory("markup");
    auto story = loadStory(data);
    ink::runtime::globals globals = story->new_globals();
    ink::runtime::runner runner = story->new_runner(globals);
    const std::string line = nextLine(runner);
    // "I ", the colour's 4 bytes, then the rest.
    const std::string rest = std::string("told") + markup::COLOR_END + " you, Tam." + markup::WAIT + char(30);
    CHECK(line.size() == 6 + rest.size() && line.compare(0, 2, "I ") == 0 && line[2] == markup::COLOR);
    CHECK(line.substr(6) == rest);
    CHECK((tags(runner) == std::vector<std::string>{"speaker:mira", "note:[as written]"}));
}
