// StoryPanel: an ink story written and played in the editor (docs/dialogue-plan.md, D5). Opened by a
// double-click on a story (dialogue/NAME.ink) in FileSystem.
//
//   Text (left)   the .ink file in a text editor (ImGuiColorTextEdit; colours from ink_tokens.h).
//                 Ctrl+S or Save writes it; inklecate's errors are marked on their lines. Closing the
//                 panel or the project, or quitting, saves unsaved text (nothing is lost). A change
//                 made outside (the code editor) is read in if the panel has none of its own.
//   Play (right)  the story played by the engine's own runtime (story_playthrough.h): its lines with
//                 their tags, the choices to click, Step back, a knot to start from, the story's
//                 variables (changeable while playing) and the ink limits' use, folded
//
// The app compiles the story (story_compiler.h) when it opens and after each save in dialogue/, and
// hands the result in; the play-through then starts again from the chosen knot. inklecate's errors
// also go to the Output and Problems panels.

#pragma once

#include "editor/project/stories/story_compiler.h"
#include "editor/project/stories/story_outline.h"
#include "editor/project/stories/registered_flag_table.h"
#include "editor/project/stories/registered_item_table.h"
#include "editor/project/stories/story_playthrough.h"
#include "third_party/imgui_color_text_edit/TextEditor.h"

#include "imgui.h"

#include <map>
#include <string>

class StoryPanel
{
public:
    static constexpr const char *WINDOW_ID = "###Story";

    StoryPanel();

    // Shows `story` (its file read from `projectFolder`), saving the one shown before; compiling is
    // the app's.
    void open(const std::string &projectFolder, const std::string &story);
    // Saves unsaved text, then closes.
    void close();
    const std::string &story() const { return story_; }
    bool isOpen() const { return !story_.empty(); }
    // A compile of the open story finished: the file is read again if it changed outside, errors
    // are marked and, if it compiled, the play-through starts again.
    void compiled(const StoryCompileResult &result);
    // Puts the text cursor on a line (1-based), as a click on one of its problems does.
    void goToLine(int line);
    // Writes the text to the file if it has unsaved changes. false (and `error`) if it can't.
    bool save(std::string &error);
    // Whether the text editor had the keyboard last frame: the app's shortcuts then stand down.
    bool textFocused() const { return textFocused_; }

    // What the panel asks the app to do.
    struct Request
    {
        bool openInCodeEditor = false; // the .ink file, at the cursor's line
        int line = 1;
        std::string saveError; // a save that failed
    };
    // Draws the panel while a story is open (its close button closes it).
    Request draw(ImFont *mono);

private:
    std::string path() const { return folder_ + "/dialogue/" + story_ + ".ink"; }
    void drawToolbar(Request &request);
    void drawPlay();
    void drawVariables();
    void drawBag();
    void drawFlags();
    void drawLimits();

    std::string folder_, story_;
    TextEditor text_;
    std::string savedText_;       // the file as last read or written
    bool dirty_ = false;          // the text differs from savedText_
    bool changedOutside_ = false; // the file changed on disk while the text had unsaved changes
    bool textFocused_ = false;
    StoryOutline outline_;
    RegisteredItemTable items_; // the game's data/items.json, read again at each compile
    RegisteredFlagTable flags_; // the game's data/flags.json, likewise (before play_, which outlives neither)
    StoryPlaythrough play_;
    std::string knot_; // where Restart starts ("" the beginning)
    enum class Compile
    {
        Running,
        Ok,
        Failed,
    } compile_ = Compile::Running;
    int errors_ = 0, warnings_ = 0;
    std::map<std::string, std::string> edits_; // a variable's field while it is being typed in
    size_t shownEntries_ = 0;                  // transcript entries when last drawn (scrolls to new ones)
};
