// Tests for the TypeCatalog's scripting reference (editor/project/node_types/type_catalog.h): code
// members and reference pages read from docs.json.

#include "editor/project/node_types/type_catalog.h"
#include "tests/check.h"

namespace {

const char *REGISTRY = R"json({ "types": [
    { "name": "Node", "base": "", "signals": [], "methods": [ { "name": "hide", "args": "()" } ] }
] })json";

const char *DOCS = R"json({
  "types": [ { "name": "Node", "summary": "A node.", "details": "",
               "members": [ { "name": "hide", "kind": "method", "summary": "Hides it.", "signature": "void hide()" } ],
               "code": [
                 { "name": "process", "qualified": "Node::process", "kind": "function",
                   "signature": "virtual void process(fx12 delta)", "summary": "Each frame.", "details": "", "virtual": true },
                 { "name": "count", "qualified": "Node::count", "kind": "function",
                   "signature": "static int count()", "summary": "How many.", "details": "Live ones.", "static": true } ] } ],
  "enums": [],
  "pages": [
    { "name": "SceneTree", "summary": "The tree.", "details": "", "file": "duality/nodes/tree/scene_tree.h", "entries": [] },
    { "name": "Input", "summary": "Buttons.", "details": "Read once a frame.", "file": "duality/core/input/input.h",
      "entries": [ { "name": "pressed", "qualified": "input::pressed", "kind": "function",
                     "signature": "bool pressed(const char *action)", "summary": "Went down.", "details": "" } ] } ]
})json";

} // namespace

TEST(type_catalog_reads_code_members)
{
    TypeCatalog c;
    std::string error;
    CHECK(c.load(REGISTRY, DOCS, error));
    const CatalogType *node = c.find("Node");
    CHECK(node && node->code.size() == 2);
    if (!node || node->code.size() != 2)
        return;
    CHECK(node->code[0].name == "process" && node->code[0].isVirtual && !node->code[0].isStatic);
    CHECK(node->code[0].signature == "virtual void process(fx12 delta)");
    CHECK(node->code[1].qualified == "Node::count" && node->code[1].isStatic && node->code[1].details == "Live ones.");
    CHECK(node->methods.size() == 1 && node->methods[0].signature == "void hide()");
}

TEST(type_catalog_reads_pages_sorted)
{
    TypeCatalog c;
    std::string error;
    CHECK(c.load(REGISTRY, DOCS, error));
    CHECK(c.pages().size() == 2 && c.pages()[0].name == "Input" && c.pages()[1].name == "SceneTree");
    const CatalogPage *input = c.findPage("Input");
    CHECK(input && input->details == "Read once a frame." && input->file == "duality/core/input/input.h");
    CHECK(input && input->entries.size() == 1 && input->entries[0].qualified == "input::pressed");
    CHECK(c.findPage("Tween") == nullptr);
}

TEST(type_catalog_without_docs_has_no_pages)
{
    TypeCatalog c;
    std::string error;
    CHECK(c.load(REGISTRY, DOCS, error));
    CHECK(c.load(REGISTRY, "", error)); // loading again forgets the old pages
    CHECK(c.pages().empty() && c.find("Node") && c.find("Node")->code.empty());
}
