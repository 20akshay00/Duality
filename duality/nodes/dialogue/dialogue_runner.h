// DialogueRunner: plays an ink story (docs/dialogue-plan.md, D3). It never draws: views listen to
// its signals (lineShown, choicesOffered, tagged, ended) and call advance() / choose(i).
//
// The story itself is held by the engine (duality/story/loaded_story.h), so a runner in another
// scene goes on where this one stopped. A line is fetched in slices of FETCH_BUDGET_MICROS a
// frame; the first slice runs inside advance(), so a short line arrives at once.
//
//     { "name": "Talk", "type": "DialogueRunner", "props": { "story": "familiar", "autostart": true } }
//     "connections": [ { "from": "Talk", "signal": "lineShown", "to": "Box/Text", "method": "showLine" } ]
#pragma once
#include "duality/nodes/object/node.h"
#include "duality/nodes/object/signal.h"
#include <cstdint>

class AnyGameFlags;
class AnyItemBag;
class LoadedStory;

/// Plays an ink story: emits each line, the choices, and the tags, and waits for the game.
///
/// A writer writes the story in ink, inkle's language for branching dialogue, as
/// `dialogue/NAME.ink` in the game's folder; `story` names it. The runner draws nothing.
/// A text box or speech bubble listens to it and shows the lines:
///
///     talk->lineShown.connect<&Box::showLine>(this);     // Box::showLine(const char *text)
///     talk->choicesOffered.connect<&Box::showChoices>(this);
///     talk->start("cellar");                             // the knot `=== cellar ===`
///     ...
///     talk->advance();                                   // the player pressed A
///     talk->choose(1);                                   // or picked the second choice
///
/// Tags carry data for the game: `#speaker: wizard` on a line emits `tagged("speaker", "wizard")`
/// before `lineShown`, and `tag("speaker")` reads it while the line shows. Game code reads and sets
/// the story's variables (`getInt("trust")`), and saves the story into its save data with `save()`.
///
/// The story stays loaded when the scene changes, with its variables and its place, until
/// `unloadStory()`: a runner in the next scene with the same `story` goes on from there. Only one
/// runner per story may be in the tree. A loaded story takes about 20 KB of RAM besides its file.
///
/// A translated story sits beside its original as `dialogue/NAME.fr.ink` (the language's code from
/// strings.csv). A runner loads the current language's story when there is one, else `NAME.ink`. A
/// story already loaded keeps its language: after a language change (`onLanguageChanged()`), call
/// `reloadStory()`, or `unloadStory()` it so the next runner loads the new one. Its variables and place
/// are lost: the translations can't share them.
class DialogueRunner : public Node
{
    DL_NODE(DialogueRunner, Node)
public:
    /// The story to play: the name of a file in the game's `dialogue/` folder, without `.ink`.
    /// Read when the runner enters the tree. Without that file the runner stays silent, and
    /// calling it stops the game with the name it looked for.
    /// @story
    const char *story = "";
    /// Start the story when the runner enters the tree, at `knot`.
    bool autostart = false;
    /// Where autostart starts: a knot (`cellar`) or a stitch (`cellar.stairs`); empty goes on from
    /// where the story is (its beginning, the first time).
    /// @showIf autostart true
    const char *knot = "";

    /// Emitted with each line's text (its markup already baked), after the line's tags. The text
    /// stays valid until the next line arrives.
    Signal<const char *> lineShown;
    /// Emitted when the story offers choices, with how many; `choiceText(i)` reads them.
    Signal<int> choicesOffered;
    /// Emitted for each tag on a line, before `lineShown`: `#speaker: wizard` gives "speaker" and
    /// "wizard"; a bare `#angry` gives "angry" and "".
    Signal<const char *, const char *> tagged;
    /// Emitted when the story has nothing more to say. `start()` begins again.
    Signal<> ended;

    /// Goes to a knot or stitch (`cellar`, `cellar.stairs`) and shows its first line; empty goes on
    /// from where the story is. Stops on the crash screen if there is no such knot.
    void start(const char *knot);
    /// Shows the next line; after the last line before a choice, offers the choices; after the
    /// story's last line, emits `ended`. Does nothing while a line is on its way or choices wait.
    void advance();
    /// Takes choice `index` (0 is the first) of those offered and shows what follows it.
    void choose(int index);

    /// The line showing now ("" before the first one).
    const char *line() const;
    /// The value of a tag on the line showing now (`#speaker: wizard`: tag("speaker") is "wizard",
    /// a bare `#angry` gives ""); nullptr if the line hasn't that tag.
    const char *tag(const char *name) const;
    /// How many choices are offered now; 0 unless the story waits for `choose()`.
    int choiceCount() const;
    /// The text of choice `index` (0 is the first).
    const char *choiceText(int index) const;
    /// Whether the story is between its first and last line: false before `start()` and after
    /// `ended`.
    bool isRunning() const;

    /// A story variable (`VAR trust = 0`); `fallback` if there is none or it isn't a whole number.
    int getInt(const char *variable, int fallback = 0) const;
    /// Sets a story variable; false if the story has none of that name.
    bool setInt(const char *variable, int value);
    /// A true/false story variable; `fallback` if there is none.
    bool getBool(const char *variable, bool fallback = false) const;
    /// Sets a true/false story variable; false if the story has none of that name.
    bool setBool(const char *variable, bool value);
    /// A text story variable; `fallback` if there is none. Valid until the story's next line.
    const char *getString(const char *variable, const char *fallback = "") const;
    /// Sets a text story variable (the story keeps a copy); false if it has none of that name.
    bool setString(const char *variable, const char *value);

    /// Writes the story's state (its variables, its place, the choices offered) into `out`, for
    /// a byte array in the game's save data, and returns how many bytes it used. Stops on the
    /// crash screen if it doesn't fit, with the size it needs. Not while a line is on its way.
    int save(uint8_t *out, int capacity) const;
    /// Puts the story back where `save` left it; false if `data` isn't a save of this story. Then
    /// `advance()` shows the line after the one that was showing, or `choicesOffered` is emitted
    /// again for the choices that were offered. Takes a moment and some memory: call it while a scene loads.
    bool restore(const uint8_t *data, int size);
    /// The bag the story's item functions use: in ink, `has_item("old_key")`, `item_count("coin")`,
    /// `give_item("potion", 2)` and `take_item("coin", 5)` (the last two return how many moved).
    /// Usually the bag in the game's save data: `runner->useItemBag(progress.items)`. The story
    /// keeps it across scenes until it is unloaded; the bag must live as long. Call it before the
    /// runner enters the tree if the story starts on its own (`autostart`) and uses an item at once.
    void useItemBag(AnyItemBag &bag);
    /// The flags every story reads and writes: in ink, `get_flag("boss_beaten")`,
    /// `set_flag("boss_beaten", true)` and `add_flag("smith_visits", 1)`, with data/flags.json's
    /// names. Call it once at start-up with the GameFlags in the game's save data:
    /// `DialogueRunner::useGameFlags(progress.flags)`. They must live as long as the game (a global does).
    static void useGameFlags(AnyGameFlags &flags);
    /// Frees a story that no runner in the tree uses, and forgets its state. The next runner that
    /// names it starts it afresh.
    static void unloadStory(const char *story);
    /// Loads the story again in the current language (`dialogue/NAME.fr.ink` in French, when there
    /// is one), from its start: its variables and place are lost. Call it after a language change,
    /// then `start()`. Takes a moment and some memory, like loading a scene.
    void reloadStory();
    /// The runner in the tree that plays `story`, on either screen; nullptr if none does. A view in
    /// the other screen's scene finds its runner this way.
    static DialogueRunner *playing(const char *story);

    // The engine's story behind the runner (nullptr outside the tree).
    LoadedStory *loadedStory() const { return loaded_; }

    // How long a line's fetch may take each frame. A line can cost 3.6 ms on the DSi.
    static constexpr uint32_t FETCH_BUDGET_MICROS = 2000;

    // A code-built scene's nodes may be destroyed without leaving the tree first.
    ~DialogueRunner() override { engineExitTree(); }

protected:
    void engineEnterTree() override;
    void engineExitTree() override;
    void engineProcess() override;

private:
    void pump(); // works on a fetch and emits what is due
    LoadedStory &story_() const;

    LoadedStory *loaded_ = nullptr;
    AnyItemBag *itemBag_ = nullptr; // handed to the story when it is loaded (useItemBag before entering)
    DialogueRunner *nextPlaying_ = nullptr; // the list of runners with a story, both trees'
    static DialogueRunner *firstPlaying_;
    bool announced_ = false; // choicesOffered or ended emitted for the current phase
};
