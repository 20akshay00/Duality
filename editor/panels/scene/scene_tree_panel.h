// SceneTreePanel: the active scene's nodes as a tree (docs/editor-plan.md, section
// 5.2). Click selects; F2 or a double-click renames (Enter commits, Esc cancels),
// through a RenameNodeCommand. A right-click opens the node's menu: the app's node
// commands (add a child, instance a scene, duplicate, delete), with their shortcuts.
//
// Each row: indent guides, a fold arrow, the type's pixel icon (editor_icons.h, coloured
// by family), the name, and buttons at the right end: open the instanced scene, open
// the game type's script, show or hide the node (its `visible`). The type itself is in
// the row's tooltip. Left / Right fold and unfold the selected row.
//
// Above the rows: add a child, instance a scene, a filter (a node shows if its name or
// type contains the text, or one below it does), attach a script.
//
// An empty scene (a new one, untitled) shows its root's choices instead: 2D scene, 3D scene,
// User interface, or any type (the add-node dialog).
//
// Drag a node onto another to move it: onto the upper quarter of a row, it goes before
// that node; onto the lower quarter, after it; onto the middle, it becomes its last
// child (a MoveNodeCommand). Drop a texture from the FileSystem panel onto a row for a
// Sprite2D child showing it, a scene or a map for an instance child.
//
// An instance's insides (instance_insides.h) are listed under it, greyed, folded at
// first: clicking one selects it as a click on the canvas would, for the inspector to
// edit as overrides. They can't be renamed, moved or deleted here: that is their own
// scene's to change, which the button at the end of an instance's row (or its menu)
// opens. A selection made on the canvas unfolds the rows above it.
//
// During Play on the PC host (`remote` set), tabs switch between this scene (Local) and the running
// game's trees (Remote, remote_scene.h; F12b): the main and sub engines' nodes as the game has them,
// nodes made at run time included, read-only. Clicking one shows its live values in the Inspector.

#pragma once

#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/scene_queries/instance_insides.h"
#include "editor/project/builds/remote_scene.h"
#include "editor/output_log/output_log.h"
#include "editor/widgets/app_command_list.h"
#include "editor/widgets/tree_row.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

class TypeCatalog;
struct EditorIcon;

class SceneTreePanel
{
public:
    // `openable`: the scenes that have a file to open (maps' scenes don't).
    // Returns the name of a scene to open, or "".
    std::string draw(SceneDocument *doc, OutputLog &log, AppCommandList &commands, const SceneTextSource &sources,
                     const std::vector<std::string> &openable, const TypeCatalog &catalog);
    // The active scene's configuration warnings, by node (scene_warnings.h); nullptr: none.
    const std::vector<std::vector<std::string>> *warnings = nullptr;
    // The running game, while Play runs on the PC host; nullptr otherwise (the app sets it each frame).
    RemoteScene *remote = nullptr;
    // The Remote tab is showing: the Inspector shows the running game's node.
    bool showingRemote() const { return remote && remoteTab_; }

private:
    // One row, as drawn: what it shows and which buttons it has.
    struct RowLook
    {
        std::string name, type; // type: for the icon and the tooltip ("instance: NAME" for an instance)
        std::string tooltip;
        int depth = 0;
        bool hasChildren = false, defaultOpen = true, forceOpen = false;
        bool selected = false, inside = false, renaming = false;
        bool script = false;     // a game type: a button opens its script
        std::string openScene;   // a scene the row's button opens ("" for none)
        int visible = -1;        // -1: no visible property; 0 hidden; 1 shown
        std::string processMode; // its mode in force if not its parent's (process_modes.h), else ""
        bool locked = false, grouped = false; // its own canvas flags (canvas_flags.h): a button clears each
        std::string warning;     // its configuration warnings, one per line ("" for none)
    };
    struct RowEvents
    {
        bool open = false;
        bool select = false;     // clicked (left or right) on the row
        bool doubleClicked = false;
        bool toggleVisible = false, openScript = false, openScene = false;
        bool unlock = false, ungroup = false;
    };
    // The row's selectable (the item the caller then gives a drag source, a drop target
    // and a menu), then its drawing and buttons.
    TreeRowLook treeLook(const RowLook &look) const;
    // An empty scene's root: 2D, 3D, user interface, or another type.
    void rootChoices(SceneDocument &doc, AppCommandList &commands, const TypeCatalog &catalog);
    void rowBegin(const RowLook &look);
    RowEvents rowEnd(const RowLook &look, const std::function<void()> &nameField);

    void toolbar(AppCommandList &commands);
    // Local / Remote, while the game runs; true when Remote is chosen.
    bool remoteTabs();
    void drawRemote(RemoteScene &remote);
    void drawRemoteNode(RemoteScene &remote, const RemoteNode &node, int depth);
    bool remoteShows(const RemoteNode &node) const; // it or a node below it matches the filter
    bool remoteTab_ = false;
    bool iconButton(const char *id, const EditorIcon &icon, float width, bool enabled, const char *tooltip);
    bool filtered() const { return !filter_.empty(); }
    bool matches(const std::string &name, const std::string &type) const;
    bool nodeShows(const SceneDocument &doc, int index);
    bool insideShows(const InstanceInside &inside) const;

    void drawNode(SceneDocument &doc, int index, int depth, OutputLog &log, AppCommandList &commands);
    void drawInside(SceneDocument &doc, int owner, const InstanceInside &inside, int depth, OutputLog &log,
                    AppCommandList &commands);
    // Drops on a row: node `index`, or (with `inner`) the node at that path inside the instance
    // `index`, where a dropped node or asset is added (Godot's editable children).
    void dropTarget(SceneDocument &doc, int index, const std::string &inner = "");
    // The names the instanced scene gives the children at `inner` inside instance `index` (none if
    // it isn't one).
    std::vector<std::string> insideNames(const SceneDocument &doc, int index, const std::string &inner);
    void openMenuItem(const std::string &name);
    bool canOpen(const std::string &name) const;
    void startRename(SceneDocument &doc, int index);
    void renameField(SceneDocument &doc, int index, OutputLog &log);
    const std::vector<InstanceInside> &insidesOf(const std::string &sceneName);

    const SceneDocument *renamingIn_ = nullptr;
    int renaming_ = -1;      // the node being renamed, or -1
    std::string newName_;
    bool focusField_ = false;

    // A drop, done once the tree is drawn (the list mustn't change while it is).
    struct Move
    {
        int node = -1, parent = -1, position = -1;
        std::string inner;              // a place inside the instance `parent` ("" its own children)
        std::vector<std::string> innerNames;
    } pendingMove_;
    // An asset dropped on a row: a node to add under it, once the tree is drawn.
    struct Add
    {
        int parent = -1;
        OrderedJson node;
        std::string inner;
        std::vector<std::string> innerNames;
    } pendingAdd_;

    // Instances' insides by scene name, read again when the scene changes.
    const SceneDocument *insidesDoc_ = nullptr;
    uint64_t insidesRevision_ = 0;
    std::map<std::string, std::vector<InstanceInside>> insides_;
    std::map<std::string, std::string> sceneModes_; // each instanced scene's root's processMode, kept as insides_
    const SceneTextSource *sources_ = nullptr;
    const std::vector<std::string> *openable_ = nullptr;
    const TypeCatalog *catalog_ = nullptr;

    // The selection last drawn: a new one unfolds the rows above it (once).
    const SceneDocument *shownDoc_ = nullptr;
    int shownNode_ = -1;
    std::string shownInner_;
    std::string reveal_; // the path to unfold to, from the root; "" for none
    bool revealing_ = false;

    std::string filter_;
    std::string toOpen_;

    // The row being drawn (between rowBegin and rowEnd).
    TreeRow row_;
    TreeRowLook rowLook_;
};
