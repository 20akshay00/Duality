// LoadedStory: one ink story the engine holds (docs/dialogue-plan.md, D3), with the compiled story,
// its globals and its one runner from the vendored inkcpp (third_party/inkcpp/README.md).
//
// The engine, not a scene, holds it: story::load creates it the first time something names the
// story and keeps it until story::unload, so its variables and its place survive scene changes.
// A DialogueRunner node is a handle to one. Making it allocates (the story file, about 20 KB of
// inkcpp storage); call load while a scene loads, never during play. Playing allocates nothing.
//
// A line is fetched in slices under a time budget (fetch), because one line can cost 3.6 ms on
// the DSi. Nothing is fetched ahead: the story's variables and tags never run ahead of the line
// that is showing.
#pragma once
#include "duality/core/memory/engine_limits.h"
#include <cstdint>

namespace ink::runtime {
class story;
class globals_interface;
class runner_interface;
} // namespace ink::runtime

class LoadedStory
{
public:
    enum class Phase : uint8_t
    {
        Waiting,  // between lines: advance() fetches the next one (also before the first line)
        Fetching, // a line is on its way: fetch() works on it
        Line,     // a line arrived: line() and the tags are valid
        Choices,  // waiting for choose(i)
        Ended,    // the story has nothing more to say (start() begins again)
    };

    const char *name() const { return name_; }
    Phase phase() const { return phase_; }

    // Goes to the knot (a "knot" or "knot.stitch" name) and starts fetching its first line. With
    // nullptr or "" it goes on from where the story is (a new story: its first line). false if
    // there is no such knot (nothing changes).
    bool start(const char *knot);
    // From Line or Waiting: starts fetching the next line, or offers the choices, or ends.
    void advance();
    // From Choices: takes choice i and starts fetching what follows it.
    void choose(int index);
    // Works on a fetch for about `budgetMicros`. true when the fetch finished in this call: the
    // phase is then Line.
    bool fetch(uint32_t budgetMicros);
    // Instructions run between clock readings in fetch. An instruction costs about a microsecond
    // on the DSi, so a fetch overshoots its budget by well under 0.1 ms. (Tests set 1.)
    static inline uint32_t stepsPerSlice = 32;

    // The line that arrived, without its newline. Valid until the next fetch finishes.
    const char *line() const { return line_; }
    // The line's tags (`#speaker: wizard` is one tag, "speaker: wizard"). Valid until advance().
    int tagCount() const;
    const char *tagAt(int index) const;
    // The value of the line's tag `name: value` (or "" for a bare `#name`); nullptr if absent.
    const char *tag(const char *name) const;

    int choiceCount() const;
    const char *choiceText(int index) const;

    // The story's global variables (ink `VAR`). A missing variable or the wrong type reads as
    // the fallback; set returns false.
    int32_t getInt(const char *variable, int32_t fallback = 0) const;
    bool setInt(const char *variable, int32_t value);
    bool getBool(const char *variable, bool fallback = false) const;
    bool setBool(const char *variable, bool value);
    const char *getString(const char *variable, const char *fallback = "") const;
    bool setString(const char *variable, const char *value);

    // Writes the story's state (variables, place, choices on offer) into `out`. Returns the bytes
    // written. Stops on the crash screen if it doesn't fit, naming the size it needs, or while a
    // line is being fetched.
    int save(uint8_t *out, int capacity) const;
    // Puts the story back where save left it. Like loading, this allocates: call it while a scene
    // loads. Afterwards the phase is Choices if choices were on offer, else Waiting (advance()
    // goes on after the line that was showing) or Ended. false if the data isn't a save of this
    // story, or of an earlier version of it that inkcpp can't carry over.
    bool restore(const uint8_t *data, int size);

    // The fixed limits' use (resource monitor, crash screen): fills `uses` with up to `count` of
    // {limit name, in use, capacity}; returns how many limits there are.
    struct LimitUse
    {
        const char *setting; // "DL_INK_RUNTIME_STACK"
        int used, capacity;
    };
    int limitUses(LimitUse *uses, int count) const;

    // story::load's and story::unload's.
    bool open(const char *name, const char *language = "");
    // The language of the file that was opened ("fr" for dialogue/NAME.fr.ink); "" for NAME.ink.
    const char *language() const { return language_; }
    // Opens a compiled story already in memory and takes `bytes` (from new[]; close() frees it).
    // For the editor's play-through, which plays a LoadedStory of its own outside the list below.
    void openBytes(const char *name, uint8_t *bytes, int size);
    void close();
    bool isOpen() const { return handles_ != nullptr; }

    // The functions the story calls in the game (ink EXTERNAL): `bind` binds them to an inkcpp
    // runner, and is called for each new one the story makes (now, if none is bound yet; at each
    // restore). The functions read `context` (functionsContext()) when called, so changing it
    // needs no new binding. One `bind` per story; close() forgets both. The item and flag functions are
    // the engine's one set (nodes/dialogue/story_functions.h, docs/game-features-plan.md F10b).
    using BindFunctions = void (*)(ink::runtime::runner_interface &runner, LoadedStory &story);
    void useFunctions(BindFunctions bind, void *context);
    bool hasFunctions() const { return bind_ != nullptr; }
    void *functionsContext() const { return context_; }

    // A DialogueRunner holds the story while it is in the tree; only one at a time may.
    bool held = false;

private:
    void afterLine(); // sets the phase once nothing more is fetched (Choices, Ended or Waiting)
    void bindFunctions(); // useFunctions' bind on the current runner, once

    char name_[32] = {};
    char language_[8] = {};
    Phase phase_ = Phase::Waiting;
    const char *line_ = "";
    uint8_t *file_ = nullptr; // the compiled story, read from NitroFS
    ink::runtime::story *story_ = nullptr;
    // inkcpp's story_ptr handles hold the globals and the runner; kept behind pointers so this
    // header doesn't pull inkcpp in.
    struct Handles;
    Handles *handles_ = nullptr;
    BindFunctions bind_ = nullptr;
    void *context_ = nullptr;
    bool runnerBound_ = false; // bind_ has run on the current runner (inkcpp can't unbind)
};

namespace story {

// The story `dialogue/NAME.ink` (the build's NitroFS `dialogue/NAME.bin`): the one already loaded,
// whatever its language, or loaded now. Given a `language` ("fr"), its translation
// `dialogue/NAME.fr.ink` is taken when there is one. nullptr if there is no such file. Stops on
// the crash screen if DL_STORIES stories are loaded already.
LoadedStory *load(const char *name, const char *language = "");
// The story if it is loaded, else nullptr.
LoadedStory *find(const char *name);
// Frees a story and forgets its state. Not while a DialogueRunner holds it.
void unload(const char *name);
// Every loaded story (the resource monitor; tests).
int loadedCount();
LoadedStory *loadedAt(int index);

} // namespace story
