// FileSystemPanel: the game folder as a tree, as Godot's FileSystem dock (docs/editor-plan.md,
// section 5.8; the model is editor/project/project_files.h). Rows are drawn like the scene
// tree's (tree_row.h), with an icon per kind of file (editor/icons/files/). Folders start
// folded; the filter keeps the files whose name contains the text, and their folders.
//
// Double-click or Enter: a scene opens in a tab, a source file in the code editor, a
// folder folds or unfolds, anything else opens in the system's program for it (Aseprite,
// Tiled, a player). The menu adds: open in the system's program, show in the file
// manager, copy the path, copy the name scenes give it.
//
// Drag an asset elsewhere (dragged as its name, asset_drag.h): onto the canvas (a
// texture makes a Sprite2D, a scene or a map an instance, where it's dropped), onto a
// scene tree row (the same, as that node's child), onto an inspector field of its kind.
//
// Files dragged in from the system's file manager are copied into the project
// (editor/project/file_import.h): dropped on a folder row, into that folder if it suits
// their kind; the folder they'll land in is outlined while they're dragged over it.
//
// The folder is read again every two seconds while the panel is drawn: files added,
// renamed or deleted outside the editor show up without a refresh button.

#pragma once

#include "editor/project/editor_project.h"
#include "editor/project/project_files.h"
#include "editor/panels/tree_row.h"

#include <optional>
#include <string>
#include <vector>

struct FileSystemAction
{
    enum class Kind
    {
        OpenScene,    // name: the scene
        OpenScript,   // path: the source file
        OpenExternal, // path: the file, in the system's program for it
        ShowInFolder, // path: the file or folder, in the system's file manager
    };
    Kind kind = Kind::OpenScene;
    std::string path; // from the project folder
    std::string name;
};

class FileSystemPanel
{
public:
    std::optional<FileSystemAction> draw(const EditorProject &project, const std::string &activeScene);
    // Read the folder again on the next draw (after the editor wrote a file).
    void rescan() { scannedAt_ = -1; }
    // The selected file or folder, or nullptr.
    const ProjectFileEntry *selectedEntry() const;
    // Whether a row was clicked since the last call (the inspector then shows the file).
    bool takeClicked()
    {
        const bool c = clicked_;
        clicked_ = false;
        return c;
    }

    // Files dragged from the file manager: the point over the window (nullopt: none dragged).
    void setOsDragPoint(std::optional<ImVec2> point) { osDragPoint_ = point; }
    // The project folder a drop at `point` lands in: the folder row under it, a file
    // row's folder, "" anywhere else (each file then goes to its kind's folder).
    std::string dropFolderAt(ImVec2 point) const;
    // Select `path` (a file the editor just wrote), unfold its folders, scroll to it and
    // show it in the inspector.
    void reveal(const std::string &path);

private:
    struct DropRow
    {
        ImVec2 min, max;    // the row on screen, last frame
        std::string folder; // where a drop on it lands
    };

    void drawEntry(const ProjectFileEntry &entry, int depth, const EditorProject &project);
    std::optional<FileSystemAction> openAction(const ProjectFileEntry &entry) const;

    ProjectFileEntry tree_;
    std::string scannedFolder_;
    double scannedAt_ = -1;
    std::string filter_;
    std::string selected_; // the selected row's path
    std::optional<FileSystemAction> action_;
    bool clicked_ = false;
    TreeRow row_;
    std::vector<DropRow> dropRows_;
    std::optional<ImVec2> osDragPoint_;
    std::string dropTarget_; // the folder outlined while files are dragged over it
    std::string reveal_;
};
