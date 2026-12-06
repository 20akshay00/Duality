// DocsPanel: the built-in docs (docs/editor-plan.md, section 5.12). Every node type, the
// engine's and the game's, as a tree by base class with a filter; the chosen type's page:
// its summary and details, its bases (links), the walkthrough page about it (docs/learning/*.html,
// opened in the browser), then its properties (type, default, doc), signals and methods,
// then what game code uses beyond those: "Override" (its virtual members, `process`) and
// "Code" (`getNode`, `queueFree`). Under the tree, "Scripting": the reference pages, APIs
// that aren't node types (Input, SceneTree, fx12), each a list of declarations with docs.
// The filter matches type and page names and the names of their code members.
// The text is the `///` docs the build extracts (docs.json), the same as the tooltips
// (docs/architecture.md, step 3j).
//
// Help > Docs, or F1: opens at the selected node's type.

#pragma once

#include "editor/project/node_types/type_catalog.h"

#include "imgui.h"

#include <optional>
#include <string>

class DocsPanel
{
public:
    static constexpr const char *WINDOW_ID = "Docs";

    void show(const std::string &type); // opens the panel at `type` ("" keeps the page)
    bool isOpen() const { return open_; }

    // Draws it while open, opening as a tab in `centralNode` (beside the scenes); a walkthrough page to
    // open in the browser ("physics.html"), if one was clicked.
    std::optional<std::string> draw(const TypeCatalog &catalog, ImGuiID centralNode);

private:
    void drawTree(const TypeCatalog &catalog, const std::string &type);
    void drawPages(const TypeCatalog &catalog);
    void drawTypePage(const TypeCatalog &catalog);
    void drawScriptingPage(const TypeCatalog &catalog);

    bool open_ = false, focus_ = false;
    std::string page_ = "Node"; // a type's name, or a reference page's while `scriptingPage_`
    bool scriptingPage_ = false;
    std::string filter_;
    std::optional<std::string> walkthrough_;
};

// The walkthrough page (docs/learning/NAME.html) about a type or its nearest base that has one; "" if none.
std::string walkthroughFor(const TypeCatalog &catalog, const std::string &type);
