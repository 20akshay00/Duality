// AddNodeDialog: pick a node type (docs/editor-plan.md, section 5.3): every type the
// game has, engine and game (marked #), from the TypeCatalog.
//
//   - Without a search: recently used ones first, then all of them as the inheritance
//     tree (indented); abstract bases (CollisionObject2D) are headings, not choices.
//   - Typing filters (each word must appear in the name) to a flat list.
//   - Up / Down move, Enter takes the highlighted one, Esc closes; a double-click takes it.
//   - The highlighted type's doc (docs.json) is shown beside the list.
//
// For a new scene it also asks the scene's name (the root type is the type picked).
// Change type picks the selected node's new type (its properties stay).

#pragma once

#include "editor/project/type_catalog.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

struct AddNodeChoice
{
    std::string type;
    std::string sceneName; // new scene only
    bool changeType = false; // the selected node's new type, not a new node
    bool reparent = false;   // a new node for the selected ones to move under
};

class AddNodeDialog
{
public:
    enum class Purpose
    {
        AddChild, // a node under the selected one
        NewScene, // a scene's root, and its name
        ChangeType, // the selected node's type
        ReparentToNew, // a new node, the selected ones moved under it
    };

    void open(Purpose purpose);
    // Every frame; returns the choice once made (the dialog has closed then).
    // `nameProblem`: why a new scene's name can't be used ("" if it can).
    std::optional<AddNodeChoice> draw(const TypeCatalog &catalog,
                                      const std::function<std::string(const std::string &)> &nameProblem);

private:
    struct Row
    {
        const CatalogType *type;
        int depth;
    };
    std::vector<Row> rows(const TypeCatalog &catalog) const;
    void addTree(const TypeCatalog &catalog, const std::string &base, int depth, std::vector<Row> &out) const;

    bool opening_ = false;
    Purpose purpose_ = Purpose::AddChild;
    std::string filter_, sceneName_;
    std::string highlighted_; // a type's name
    std::vector<std::string> recent_;
};
