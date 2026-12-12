// The project list (docs/editor-plan.md, section 11, P1): the games the editor knows on this
// machine, what each row shows, the scan of the user's folders for games, and the list's file
// operations. Plain C++, tested; the view is panels/project_list_view.h, the records are kept in
// the per-user settings (app/editor_settings.h).
//
// Files are the truth: a row is read from the game's project.json each time the list opens, so a
// title changed elsewhere shows; only what the game's files can't hold (when it was last opened,
// favourite, tags) lives in the settings.

#pragma once

#include <atomic>
#include <cstdint>
#include <future>
#include <optional>
#include <string>
#include <vector>

// A game the list knows, as the settings keep it. `folder` is UTF-8 with '/' separators.
struct KnownProject
{
    std::string folder;
    int64_t lastOpened = 0; // seconds since 1970 (UTC); 0: never opened from the editor
    bool favourite = false;
    std::vector<std::string> tags;
};

// One row: the record and what the folder says now.
struct ProjectListRow
{
    KnownProject known;
    bool missing = false; // no folder, or no readable project.json: drawn greyed
    std::string title;    // project.json "title"; the folder's last part when missing
    std::string console;  // "DS" or "DSi"
    std::string iconPath; // the icon's whole path; "" for duality's default
};

ProjectListRow readProjectListRow(const KnownProject &known);

// The games under these folders: every folder with a project.json that reads as a duality project.
// The walk skips build/ and folders whose name starts with '.', and doesn't go inside a game.
// Sorted, '/' separators, no duplicates. `stop`, if given, ends the walk early when set (an empty result).
std::vector<std::string> scanForProjects(const std::vector<std::string> &scanFolders,
                                         const std::atomic<bool> *stop = nullptr);

// A scan on its own thread: a large folder (a home folder) takes seconds, and the list stays usable
// meanwhile. The destructor stops a scan in progress and waits for its thread.
class ProjectScan
{
public:
    ~ProjectScan();
    void start(const std::vector<std::string> &scanFolders); // ignored while one runs
    bool running() const { return result_.valid(); }
    // What the scan found, once, when it has finished; nothing before.
    std::optional<std::vector<std::string>> poll();

private:
    std::atomic<bool> stop_{false};
    std::future<std::vector<std::string>> result_;
};

// Adds what a scan found to `known` (at the end, never opened), except folders in `removed`
// (taken out of the list by hand) and those it holds already. True if any was added.
bool addScannedProjects(std::vector<KnownProject> &known, const std::vector<std::string> &found,
                        const std::vector<std::string> &removed);

enum class ProjectListSort
{
    LastOpened, // most recent first; never opened ones after, in the order they were added
    Title,
    Folder
};

// The rows to show, as indices into `rows`: favourites first, then the rest, each part sorted.
// `filter` matches the title or the folder, case ignored; `tag` ("" for all) must be one of the row's.
std::vector<size_t> projectListOrder(const std::vector<ProjectListRow> &rows, ProjectListSort sort,
                                     const std::string &filter, const std::string &tag);

// Every tag the records use, sorted, once each.
std::vector<std::string> projectListTags(const std::vector<KnownProject> &known);

// "a, b ,, c" -> {"a", "b", "c"}: the tags as typed in the list's field, trimmed, empty ones and
// repeats dropped.
std::vector<std::string> parseProjectTags(const std::string &text);

// The same folder whatever its spelling: '/' separators, no trailing '/', and on Windows the drive
// letter in upper case (paths from the file dialog and the command line differ there).
std::string normalProjectFolder(const std::string &folder);

// Sets project.json's "title", keeping the rest (and its leading comment). "" on success, else why.
std::string renameProjectTitle(const std::string &folder, const std::string &title);

// Copies the game beside itself, without build/: folder "NAME-copy" (then "NAME-copy2", ...; no
// space, which would stop make). The copy's project.json "name" gets "_copy" ("_copy2", ...), so
// its ROM and save data don't share the original's, and its title " (copy)". Sets `copyFolder`; "" on success, else why (nothing is left half copied).
std::string duplicateProject(const std::string &folder, std::string &copyFolder);
