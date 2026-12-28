// ProjectListView: the project list (docs/editor-plan.md, section 11, P1), drawn over the whole
// window below the menu bar when no game is open. A row per game: favourite star, icon, title,
// folder, console, last opened; a missing game greyed. Filter, tag and sort above the rows.
//
// It changes nothing itself: each click comes back as a ProjectListAction for EditorApp, which
// edits the settings or the game's files and hands the rows in again (setRows).

#pragma once

#include "editor/project/project_list/project_list.h"

#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

struct SDL_Renderer;
struct SDL_Texture;
struct SDL_Window;

struct ProjectListAction
{
    enum class Kind
    {
        Open,             // folder
        OpenOther,        // the folder dialog (Open project...)
        Rename,           // folder, text: the new title
        Duplicate,        // folder
        ShowInExplorer,   // folder
        Remove,           // folder
        RemoveMissing,
        ToggleFavourite,  // folder
        SetTags,          // folder, text: the tags as typed ("a, b")
        Rescan,
        ScanFolders,      // the settings' list of scan folders
        NewGame,          // the New game dialog wanted: EditorApp opens it (openNewGame)
        Create,           // folder: the parent folder, text: the name as typed (new_game.h)
    } kind;
    std::string folder;
    std::string text;
    bool agentNotes = false; // Create: notes for coding agents too (new_game.h)
};

class ProjectListView
{
public:
    // The icons' textures freed; before the renderer goes (which frees them itself).
    void releaseTextures();
    void setRows(std::vector<ProjectListRow> rows) { rows_ = std::move(rows); }
    const std::vector<ProjectListRow> &rows() const { return rows_; }
    // Shown above the rows until the next action ("" for none): why an open, rename or copy failed.
    void setProblem(std::string problem) { problem_ = std::move(problem); }
    // The New game dialog, its folder field starting at `parent`.
    void openNewGame(const std::string &parent);
    // The New game dialog again, its fields as they were, showing why the game wasn't made.
    void newGameFailed(std::string problem)
    {
        newGameProblem_ = std::move(problem);
        openNewGame_ = true;
    }

    // `defaultIcon`: duality's icon.bmp, for games without one.
    std::optional<ProjectListAction> draw(SDL_Renderer *renderer, const std::string &defaultIcon,
                                          const std::vector<std::string> &tags, bool anyScanFolder, bool scanning);

private:
    SDL_Texture *icon(SDL_Renderer *renderer, const std::string &path);
    void drawRow(const ProjectListRow &row, SDL_Renderer *renderer, const std::string &defaultIcon,
                 std::optional<ProjectListAction> &action);
    void drawDialogs(std::optional<ProjectListAction> &action);
    void drawNewGame(std::optional<ProjectListAction> &action, SDL_Window *window);

    std::vector<ProjectListRow> rows_;
    std::string problem_;
    std::string filter_, tag_;
    ProjectListSort sort_ = ProjectListSort::LastOpened;
    std::string selected_; // a folder
    std::map<std::string, SDL_Texture *> icons_; // by path; nullptr: it didn't load

    // The Rename and Tags dialogs: the game they act on, and the field's text.
    std::string renaming_, tagging_, dialogText_;
    bool openRename_ = false, openTags_ = false;

    // The New game dialog: its fields, and the folder its Browse... chose (SDL answers on
    // another thread, so behind a mutex).
    std::string newGameName_, newGameParent_, newGameProblem_;
    bool openNewGame_ = false;
    bool newGameAgentNotes_ = false; // the dialog's tick, off each time it opens
    std::mutex chosenMutex_;
    std::optional<std::string> chosenParent_; // guarded by chosenMutex_
};
