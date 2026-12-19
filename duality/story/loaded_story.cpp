#include "duality/story/loaded_story.h"

#include "duality/core/assert.h"
#include "duality/platform/platform.h"

#include "choice.h"
#include "globals.h"
#include "runner.h"
#include "snapshot.h"
#include "story.h"

#include <cstdio>
#include <cstring>
#include <memory>

struct LoadedStory::Handles
{
    ink::runtime::globals globals;
    ink::runtime::runner runner;
};

namespace {

LoadedStory loadedStories[DL_STORIES];

// A save starts with its length, so restore needs no size from the game.
constexpr int SAVE_HEADER = 4;

// The crash screen's line for a failed inkcpp check: every limit at its capacity, in every
// loaded story ("Full: DL_INK_CHOICES (16) in familiar").
void writeFullLimits(char *out, int capacity)
{
    int at = std::snprintf(out, size_t(capacity), "Full:");
    const int start = at;
    for (const LoadedStory &s : loadedStories)
    {
        if (!s.isOpen())
            continue;
        LoadedStory::LimitUse uses[16];
        const int n = s.limitUses(uses, 16);
        for (int i = 0; i < n && i < 16 && at < capacity; i++)
            if (uses[i].capacity > 0 && uses[i].used >= uses[i].capacity)
                at += std::snprintf(out + at, size_t(capacity - at), " %s (%d) in %s", uses[i].setting,
                                    uses[i].capacity, s.name());
    }
    if (at == start)
        out[0] = 0; // none full: say nothing
}

} // namespace

namespace ink {
extern void (*ink_fail_full_limits)(char *out, int capacity); // third_party/inkcpp/duality_ink_fail.cpp
}

bool LoadedStory::open(const char *name, const char *language)
{
    DL_ASSERT(std::strlen(name) < sizeof name_, "story: the name '%s' is longer than %d characters", name,
              int(sizeof name_) - 1);
    char path[sizeof name_ + sizeof language_ + 16];
    int file = -1;
    if (language && *language) // the translation, dialogue/NAME.LANG.ink, when there is one
    {
        std::snprintf(path, sizeof path, "dialogue/%s.%s.bin", name, language);
        file = platform::openRomFile(path);
    }
    std::snprintf(language_, sizeof language_, "%s", file >= 0 ? language : "");
    if (file < 0)
    {
        std::snprintf(path, sizeof path, "dialogue/%s.bin", name);
        file = platform::openRomFile(path);
    }
    if (file < 0)
        return false;
    // NitroFS gives no file size: count it, then read it again.
    uint8_t chunk[256];
    int size = 0;
    for (int got; (got = platform::readRomFile(file, chunk, int(sizeof chunk))) > 0;)
        size += got;
    uint8_t *bytes = new uint8_t[size];
    platform::seekRomFile(file, 0);
    const int read = platform::readRomFile(file, bytes, size);
    platform::closeRomFile(file);
    DL_ASSERT(read == size, "story: '%s' read %d of %d bytes", path, read, size);
    openBytes(name, bytes, size);
    return true;
}

void LoadedStory::openBytes(const char *name, uint8_t *bytes, int size)
{
    DL_ASSERT(std::strlen(name) < sizeof name_, "story: the name '%s' is longer than %d characters", name,
              int(sizeof name_) - 1);
    file_ = bytes;
    // freeOnDestroy false: file_ is ours, freed in close().
    story_ = ink::runtime::story::from_binary(file_, size_t(size), false);
    Handles *handles = new Handles;
    handles->globals = story_->new_globals();
    handles->runner = story_->new_runner(handles->globals);
    handles_ = handles; // only now isOpen(): the crash screen reads open stories' limits
    std::strcpy(name_, name);
    runnerBound_ = false;
    bindFunctions();
    ink::ink_fail_full_limits = writeFullLimits;
    phase_ = Phase::Waiting;
    line_ = "";
}

void LoadedStory::close()
{
    delete handles_; // runner and globals first: they point into the story
    delete story_;
    delete[] file_;
    handles_ = nullptr;
    story_ = nullptr;
    file_ = nullptr;
    name_[0] = 0;
    language_[0] = 0;
    held = false;
    bind_ = nullptr;
    context_ = nullptr;
}

void LoadedStory::useFunctions(BindFunctions bind, void *context)
{
    DL_ASSERT(!bind_ || bind_ == bind, "story '%s': its functions are bound already", name_);
    bind_ = bind;
    context_ = context;
    bindFunctions();
}

void LoadedStory::bindFunctions()
{
    if (!bind_ || !handles_ || runnerBound_)
        return;
    bind_(*handles_->runner, *this);
    runnerBound_ = true;
}

bool LoadedStory::start(const char *knot)
{
    DL_ASSERT(phase_ != Phase::Fetching, "story '%s': start while a line is being fetched", name_);
    if (knot && knot[0])
    {
        if (!handles_->runner->move_to(knot))
            return false;
    }
    line_ = "";
    phase_ = Phase::Waiting;
    advance();
    return true;
}

void LoadedStory::advance()
{
    if (phase_ != Phase::Line && phase_ != Phase::Waiting)
        return;
    if (handles_->runner->can_continue())
        phase_ = Phase::Fetching;
    else
        afterLine();
}

void LoadedStory::choose(int index)
{
    DL_ASSERT(phase_ == Phase::Choices, "story '%s': choose(%d) while no choices are offered", name_, index);
    DL_ASSERT(index >= 0 && index < choiceCount(), "story '%s': choice %d of %d", name_, index, choiceCount());
    handles_->runner->choose(size_t(index));
    line_ = "";
    phase_ = Phase::Waiting;
    advance();
}

bool LoadedStory::fetch(uint32_t budgetMicros)
{
    if (phase_ != Phase::Fetching)
        return false;
    ink::runtime::runner_interface &runner = *handles_->runner;
    const uint32_t start = platform::ticks();
    do
    {
        if (const char *text = runner.getline_alloc_steps(stepsPerSlice))
        {
            // The runtime's own copy, freed when the next line is made: dropping the newline ink
            // ends a line with doesn't touch anything else.
            char *end = const_cast<char *>(text) + std::strlen(text);
            while (end > text && (end[-1] == '\n' || end[-1] == ' '))
                *--end = 0;
            line_ = text;
            phase_ = Phase::Line;
            return true;
        }
    } while (platform::ticksToMicros(platform::ticks() - start) < budgetMicros);
    return false;
}

void LoadedStory::afterLine()
{
    ink::runtime::runner_interface &runner = *handles_->runner;
    if (runner.can_continue())
        phase_ = Phase::Waiting;
    else if (runner.has_choices())
        phase_ = Phase::Choices;
    else
        phase_ = Phase::Ended;
}

int LoadedStory::tagCount() const { return phase_ == Phase::Fetching ? 0 : int(handles_->runner->num_tags()); }

const char *LoadedStory::tagAt(int index) const
{
    DL_ASSERT(index >= 0 && index < tagCount(), "story '%s': tag %d of %d", name_, index, tagCount());
    return handles_->runner->get_tag(size_t(index));
}

const char *LoadedStory::tag(const char *name) const
{
    const size_t length = std::strlen(name);
    for (int i = 0; i < tagCount(); i++)
    {
        const char *t = tagAt(i);
        while (*t == ' ')
            t++;
        if (std::strncmp(t, name, length) != 0)
            continue;
        const char *rest = t + length;
        while (*rest == ' ')
            rest++;
        if (*rest == 0)
            return rest; // a bare #name
        if (*rest != ':')
            continue; // a longer name that starts the same
        rest++;
        while (*rest == ' ')
            rest++;
        return rest;
    }
    return nullptr;
}

int LoadedStory::choiceCount() const { return phase_ == Phase::Choices ? int(handles_->runner->num_choices()) : 0; }

const char *LoadedStory::choiceText(int index) const
{
    DL_ASSERT(index >= 0 && index < choiceCount(), "story '%s': choice %d of %d", name_, index, choiceCount());
    return handles_->runner->get_choice(size_t(index))->text();
}

int32_t LoadedStory::getInt(const char *variable, int32_t fallback) const
{
    // ink's own int32_t (int): on the ARM9 std::int32_t is long, which inkcpp doesn't take.
    auto v = handles_->globals->get<ink::int32_t>(variable);
    return v.has_value() ? v.value() : fallback;
}

bool LoadedStory::setInt(const char *variable, int32_t value)
{
    return handles_->globals->set<ink::int32_t>(variable, ink::int32_t(value));
}

bool LoadedStory::getBool(const char *variable, bool fallback) const
{
    auto v = handles_->globals->get<bool>(variable);
    return v.has_value() ? v.value() : fallback;
}

bool LoadedStory::setBool(const char *variable, bool value) { return handles_->globals->set<bool>(variable, value); }

const char *LoadedStory::getString(const char *variable, const char *fallback) const
{
    auto v = handles_->globals->get<const char *>(variable);
    return v.has_value() ? v.value() : fallback;
}

bool LoadedStory::setString(const char *variable, const char *value)
{
    return handles_->globals->set<const char *>(variable, value);
}

int LoadedStory::save(uint8_t *out, int capacity) const
{
    DL_ASSERT(phase_ != Phase::Fetching, "story '%s': save while a line is being fetched (save between lines)",
              name_);
    const size_t room = capacity > SAVE_HEADER ? size_t(capacity - SAVE_HEADER) : 0;
    const size_t length = handles_->globals->snapshot_into(out + SAVE_HEADER, room);
    DL_ASSERT(length <= room, "story '%s': saving needs %d bytes, the buffer has %d (make it larger)", name_,
              int(length) + SAVE_HEADER, capacity);
    const uint32_t stored = uint32_t(length);
    std::memcpy(out, &stored, SAVE_HEADER);
    return int(length) + SAVE_HEADER;
}

bool LoadedStory::restore(const uint8_t *data, int size)
{
    uint32_t length = 0;
    if (size < SAVE_HEADER)
        return false;
    std::memcpy(&length, data, SAVE_HEADER);
    if (length == 0 || int(length) > size - SAVE_HEADER)
        return false;
    std::unique_ptr<ink::runtime::snapshot> saved(
        ink::runtime::snapshot::from_binary(data + SAVE_HEADER, length, false));
    ink::runtime::globals globals = story_->new_globals_from_snapshot(*saved);
    if (!globals)
        return false;
    ink::runtime::runner runner = story_->new_runner_from_snapshot(*saved, globals);
    if (!runner)
        return false;
    handles_->runner = runner; // the old runner and globals go once nothing holds them
    handles_->globals = globals;
    runnerBound_ = false; // a new runner has no functions bound
    bindFunctions();
    line_ = "";
    afterLine();
    return true;
}

int LoadedStory::limitUses(LimitUse *uses, int count) const
{
    const auto g = handles_->globals->statistics();
    const auto r = handles_->runner->statistics();
    const LimitUse all[] = {
        {"DL_INK_STRING_BYTES", g.strings.bytes.size, g.strings.bytes.capacity},
        {"DL_INK_STRINGS", g.strings.string_refs.size, g.strings.string_refs.capacity},
        {"DL_INK_GLOBAL_VARIABLES", g.variables.size, g.variables.capacity},
        {"DL_INK_RUNTIME_STACK", r.runtime_stack.size, r.runtime_stack.capacity},
        {"DL_INK_REFERENCE_STACK", r.runtime_ref_stack.size, r.runtime_ref_stack.capacity},
        {"DL_INK_EVAL_STACK", r.evaluation_stack.size, r.evaluation_stack.capacity},
        {"DL_INK_CONTAINER_DEPTH", r.container_stack.size, r.container_stack.capacity},
        {"DL_INK_THREAD_DEPTH", r.threads.size, r.threads.capacity},
        {"DL_INK_CHOICES", r.choices.size, r.choices.capacity},
        {"DL_INK_ACTIVE_TAGS", r.active_tags.size, r.active_tags.capacity},
        {"DL_INK_OUTPUT_SIZE", r.output.size, r.output.capacity},
        {"DL_INK_LISTS", g.lists.lists.size, g.lists.lists.capacity},
        {"DL_INK_LIST_FLAGS", g.lists.flags.size, g.lists.flags.capacity},
        {"DL_INK_EDITABLE_LISTS", g.lists.editable_lists.size, g.lists.editable_lists.capacity},
        {"DL_INK_VARIABLE_OBSERVERS", g.variables_observers.size, g.variables_observers.capacity},
    };
    const int total = int(sizeof all / sizeof all[0]);
    for (int i = 0; i < total && i < count; i++)
        uses[i] = all[i];
    return total;
}

namespace story {

LoadedStory *find(const char *name)
{
    for (LoadedStory &s : loadedStories)
        if (s.isOpen() && std::strcmp(s.name(), name) == 0)
            return &s;
    return nullptr;
}

LoadedStory *load(const char *name, const char *language)
{
    if (LoadedStory *s = find(name))
        return s;
    for (LoadedStory &s : loadedStories)
        if (!s.isOpen())
            return s.open(name, language) ? &s : nullptr;
    DL_PANIC("story: can't load '%s': %d stories are loaded already (DL_STORIES; story::unload frees one)", name,
             DL_STORIES);
}

void unload(const char *name)
{
    LoadedStory *s = find(name);
    if (!s)
        return;
    DL_ASSERT(!s->held, "story: unload('%s') while a DialogueRunner in the tree uses it", name);
    s->close();
}

int loadedCount()
{
    int n = 0;
    for (const LoadedStory &s : loadedStories)
        n += s.isOpen();
    return n;
}

LoadedStory *loadedAt(int index)
{
    for (LoadedStory &s : loadedStories)
        if (s.isOpen() && index-- == 0)
            return &s;
    return nullptr;
}

} // namespace story
