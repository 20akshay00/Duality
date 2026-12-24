// SceneDocument: one open scene: its file's data (SceneFile, with its comments),
// its undo history, and what is selected in it (docs/editor-plan.md, section 7.3).
//
// Every change goes through execute(command): applied, then kept for undo. Saving
// writes the canonical text (scene_file.h) and only when something changed, so
// opening a scene and saving it unchanged leaves the file as it was.
//
// A new SceneDocument is untitled, Godot's way: no file and no nodes. Its tab offers
// the root (AddRootNodeCommand); saveAs() gives it its file.
//
// Nodes are addressed by index in the file's list. Their tree comes from each
// node's "parent" path ("." is the root, else a path from the root); the helpers
// below answer from a table of every node's links, made again after each change.

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h"
#include "editor/document/tree_edits/follow_node_refs_command.h"
#include "editor/document/undo/undo_history.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class SceneDocument
{
public:
    // Reads a scene file. False, with a message, if it can't be read or isn't a scene file.
    bool load(const std::string &path, std::string &error);
    // From text (tests, a new scene): `path` is where save() will write.
    bool loadText(const std::string &path, const std::string &text, std::string &error);
    // Writes the canonical text if there are unsaved changes. False, with a message, if writing
    // fails or the scene is untitled (it needs saveAs).
    bool save(std::string &error);
    // Writes it to `path`, which becomes its file, changed or not. False, with a message, if it
    // has no root yet or writing fails (it stays as it was then).
    bool saveAs(const std::string &path, std::string &error);

    const std::string &path() const { return path_; }
    // Its file was renamed or moved (the FileSystem panel's): the tab follows it, history kept.
    void fileMoved(const std::string &path)
    {
        path_ = path;
        revision_++;
    }
    bool untitled() const { return path_.empty(); } // no file yet: save asks its name
    std::string sceneName() const; // the file name without .scene.json: how scenes name it ("" if untitled)
    // Its tab's name: the scene's name, or "[empty]" (untitled, no root) or "[unsaved]" (untitled).
    std::string tabName() const;
    const SceneFile &file() const { return file_; }
    // What save() would write. Kept until the revision changes (execute compares it with the text
    // after a command; the Source tab and the preview read it every change or frame).
    const std::string &text() const;

    // --- Changes -------------------------------------------------------------------------
    void execute(std::unique_ptr<SceneCommand> command);
    // What NodeRef values are, so they follow the nodes a command moves or renames. OpenScenes sets it.
    void setNodeRefSource(NodeRefSource source) { nodeRefs_ = std::move(source); }
    bool undo();
    bool redo();
    const UndoHistory &history() const { return history_; }
    bool isDirty() const { return !history_.isAtSave(); }
    // Counts changes to the data (execute, undo, redo, load): views that mirror the
    // scene (the canvas's preview) rebuild when it differs from the one they built.
    uint64_t revision() const { return revision_; }

    // --- The node tree ---------------------------------------------------------------------
    int nodeCount() const { return int(file_.nodes.size()); }
    const OrderedJson &node(int index) const { return file_.nodes[size_t(index)].value; }
    std::string nodeName(int index) const;
    std::string nodeType(int index) const; // its "type", or "instance: NAME"
    std::string nodePath(int index) const; // from the root: "" for the root, "a/b"
    // -1 for the root, or if the parent is missing. A node added inside an instance (its
    // "parent" a path into it, Godot's editable children): that instance, and innerParentOf
    // the node there ("walker/Skeleton3D" -> the instance walker, inner "Skeleton3D").
    int parentOf(int index) const;
    std::string innerParentOf(int index) const; // "" unless the parent is inside an instance
    std::vector<int> childrenOf(int index) const; // its own children (not those added inside it)
    // The nodes added at `inner` inside the instance `instance` ("": its own children).
    std::vector<int> childrenInside(int instance, const std::string &inner) const;
    // The node's siblings, itself included: the children at its parent's place, in file order.
    std::vector<int> siblingsOf(int index) const;
    // Can node `index` be called `name`? Empty if so, else why not.
    std::string renameProblem(int index, const std::string &name) const;
    // The node at a path from the root ("" is the root); -1 if none.
    int nodeAtPath(const std::string &path) const;
    // Which node of this file a path in the running scene belongs to: the node itself,
    // or the instance it's inside, with the rest of the path (`inner`, "" for the node
    // itself). A path through an instance's insides: "level/objects/coin3" is
    // node "level" (an instance), inner "objects/coin3". -1 if no node owns it.
    int ownerOf(const std::string &path, std::string &inner) const;

    // --- View state (not part of the scene, not undone) -------------------------------------
    // The selection: a node of the file (`selected`), or a node inside the instance
    // `selected` is (`selectedInner`, its path there; "" for the node itself).
    int selected = -1;
    std::string selectedInner;
    std::string selectedPath() const; // from the root, as in the running scene
    void select(int node, std::string inner = "")
    {
        selected = node;
        selectedInner = std::move(inner);
        alsoSelected.clear();
        selections++;
    }
    // More of the file's own nodes, selected with the main one (Ctrl/Shift+click, a box on
    // the canvas). `selected` stays the main one: the inspector's, the gizmos'. Edits that
    // can (move, delete, duplicate, copy, a property set) go to all of them.
    std::vector<int> alsoSelected;
    // The file's own selected nodes: the main one first (unless it's inside an instance).
    std::vector<int> selection() const;
    bool isSelected(int node) const; // one of the file's own, main or not
    // Ctrl+click: in or out of the selection; one put in becomes the main one.
    void toggleSelected(int node);
    // The nodes, the first the main one (none: nothing selected).
    void selectMany(const std::vector<int> &nodes);
    // select() calls so far: a click on the node already selected counts too (the inspector
    // goes back from a file to the nodes).
    uint64_t selections = 0;

private:
    bool writeTo(const std::string &path, std::string &error); // then marked saved
    std::string path_;
    SceneFile file_;
    void keepSelectionValid(); // after a change: a selection past the end goes to the root
    int countAtSelection_ = 0; // a change in the node count drops alsoSelected (indices moved)
    UndoHistory history_;
    NodeRefSource nodeRefs_;
    uint64_t revision_ = 0;
    // What parentOf, innerParentOf and childrenOf answer, for every node at once. Found from
    // the paths, each answer costs a scan of the nodes. The scene tree asks for every row on
    // every frame, which was N^3 a frame (a 130-node scene took seconds). So the answers are
    // worked out in one pass and kept until the revision changes: every change to file_ bumps it.
    struct NodeLinks
    {
        int parent = -1;
        std::string innerParent;
        std::vector<int> children; // its own, in file order
    };
    const std::vector<NodeLinks> &links() const;
    mutable std::vector<NodeLinks> links_;
    mutable uint64_t linksRevision_ = UINT64_MAX; // none yet
    mutable std::string text_; // text(), as of textRevision_
    mutable uint64_t textRevision_ = UINT64_MAX;
};
