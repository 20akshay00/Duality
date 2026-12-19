// The Strings panel (docs/game-features-plan.md, F9): the game's strings.csv as a grid, a row per key
// and a column per language. A cell edits in place on one line; the selected row's texts also show
// below the grid, several lines each, for long text and markup. An empty cell is marked: the game
// shows the first language's text there (its hint). A character the DS fonts lack (beyond Latin-1)
// is marked as the build's error.
//
// The table is the app's StringSheet (the canvas previews it, the inspector suggests its keys); the
// panel only edits it. While the panel has focus its own Ctrl+Z / Ctrl+Y / Ctrl+S act on the sheet and
// the app's shortcuts stand down, as for the Story panel. Saving is the sheet's: Ctrl+S, the toolbar,
// Play and closing.
#pragma once

#include "imgui.h"

#include <string>
#include <vector>

class StringSheet;

class StringsPanel
{
public:
    static constexpr const char *WINDOW_ID = "###Strings";

    void open() { open_ = true; }
    bool isOpen() const { return open_; }
    // Whether the panel had focus last frame: the app's shortcuts then stand down.
    bool focused() const { return focused_; }

    // What the panel asks the app to do.
    struct Request
    {
        bool create = false;        // make strings.csv (the game has none)
        bool reload = false;        // read the file again (after fixing it outside)
        bool openInCodeEditor = false;
        bool save = false;
        std::string renamedFrom, renamedTo; // a key renamed: the scenes follow
    };
    // `loadErrors`: why the file couldn't be read, while `sheet` isn't open.
    Request draw(StringSheet &sheet, const std::vector<std::string> &loadErrors, ImFont *mono);

private:
    void drawToolbar(StringSheet &sheet, Request &request);
    void drawGrid(StringSheet &sheet, float height, ImFont *mono);
    void drawSelectedRow(StringSheet &sheet);
    void drawNameDialog(StringSheet &sheet, Request &request);
    bool shown(const StringSheet &sheet, int row) const; // passes the filter

    bool open_ = false;
    bool focused_ = false;
    int selected_ = -1; // the selected row
    std::string filter_;

    // The small dialog that names a new key, a key's new name or a new language.
    enum class Naming
    {
        None,
        AddKey,
        RenameKey,
        AddLanguage,
    };
    Naming naming_ = Naming::None;
    bool namingOpened_ = false;
    std::string name_;
    int namingRow_ = -1;
};
