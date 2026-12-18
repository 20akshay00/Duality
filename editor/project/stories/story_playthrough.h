// StoryPlaythrough: a story played in the editor (docs/dialogue-plan.md, D5) with the engine's own
// LoadedStory, so its lines, tags, choices and ink limits are the game's. It plays until the story
// offers choices or ends, keeping what was said as a transcript.
//
// Step back puts the story where it was before the last choice: a save is taken before each
// choice and restored, so it is exact even where the story uses randomness. Variables changed
// in the panel after that choice go back too.
//
// An engine stop (a full DL_INK_* limit, a failed check) ends the play-through with its message
// in error(); the editor carries on. Plain C++ (no SDL, no ImGui), tested in tests/editor/project/.

#pragma once

#include "duality/story/loaded_story.h"
#include "editor/project/stories/story_outline.h"

#include <cstdint>
#include <string>
#include <vector>

class StoryPlaythrough
{
public:
    struct Entry
    {
        bool chosen = false;           // a choice the player took, else a line the story said
        std::string text;              // markup as written ([color=gold]), not the baked codes
        std::vector<std::string> tags; // "speaker: wizard"
    };

    // A run that says this many lines without offering a choice stops there (a story that loops
    // on its own).
    static constexpr int MAX_LINES_PER_RUN = 500;

    StoryPlaythrough() = default;
    StoryPlaythrough(const StoryPlaythrough &) = delete;
    StoryPlaythrough &operator=(const StoryPlaythrough &) = delete;
    ~StoryPlaythrough() { story_.close(); }

    // Takes a compiled story (dlstory's .bin) and plays it from `knot` ("" its beginning).
    void load(const std::string &name, std::vector<uint8_t> compiled, const std::string &knot);
    bool loaded() const { return !compiled_.empty(); }
    // Plays again from `knot` ("" the beginning), with the variables as the story declares them.
    void restart(const std::string &knot);
    void choose(int index);
    bool canStepBack() const { return !steps_.empty(); }
    void stepBack();

    const std::vector<Entry> &transcript() const { return transcript_; }
    const std::vector<std::string> &choices() const { return choices_; }
    bool ended() const { return ended_; }
    // Why the play-through stopped: an engine stop, a knot that doesn't exist, the line limit.
    // "" while it plays.
    const std::string &error() const { return error_; }

    // A variable's value as text ("3", "true", "Ada"); "" for kinds LoadedStory can't read.
    std::string valueText(const StoryVariable &variable) const;
    // Sets a variable from text ("3", "true" / "false", anything for a string). false if the text
    // doesn't suit the kind or the story has no such variable.
    bool setValue(const StoryVariable &variable, const std::string &text);

    // Each ink limit's use now, and the highest seen since the play-through started (sampled after
    // each line and each choice; LoadedStory::limitUses).
    struct LimitRow
    {
        const char *setting; // "DL_INK_CHOICES"
        int now, peak, capacity;
    };
    std::vector<LimitRow> limits() const;

private:
    // Fetches and records lines until choices, the end, an error or the line limit.
    void run();
    void stop(const std::string &why);
    void samplePeaks();

    struct Step
    {
        std::vector<uint8_t> save; // LoadedStory::save before the choice
        size_t transcriptSize;
    };

    std::string name_;
    std::vector<uint8_t> compiled_;
    LoadedStory story_;
    std::vector<Entry> transcript_;
    std::vector<std::string> choices_;
    std::vector<Step> steps_;
    bool ended_ = false;
    std::string error_;
    std::vector<int> peaks_; // per limit, in limitUses' order
};
