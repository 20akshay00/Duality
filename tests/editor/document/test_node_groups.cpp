// Groups in the editor (scene_queries/node_groups.h, value_edits/set_group_membership_command.h): saved
// on the node's entry in the order added, undone, read back, and an instance's groups from its scene.

#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/scene_queries/node_groups.h"
#include "editor/document/value_edits/set_group_membership_command.h"
#include "tests/check.h"

namespace {

const char *LEVEL = R"({ "nodes": [ { "name": "Level", "type": "Node2D" },
    { "name": "Wall", "type": "Node2D", "parent": "." },
    { "name": "Gate", "type": "Node2D", "parent": "." },
    { "name": "Bush", "instance": "bush", "parent": ".", "groups": ["light"] } ] })";

std::optional<std::string> source(const std::string &name)
{
    if (name == "bush")
        return R"({ "nodes": [ { "name": "Bush", "instance": "plant", "groups": ["burnable", "light"] } ] })";
    if (name == "plant")
        return R"({ "nodes": [ { "name": "Plant", "type": "Node2D", "groups": ["green"] } ] })";
    return std::nullopt;
}

} // namespace

TEST(node_groups_are_saved_in_order_and_undone)
{
    SceneDocument doc;
    std::string error;
    CHECK(doc.loadText("level.scene.json", LEVEL, error));
    const std::string before = doc.text();

    doc.execute(std::make_unique<SetGroupMembershipCommand>(std::vector<int>{1, 2}, "burnable", true));
    doc.execute(std::make_unique<SetGroupMembershipCommand>(std::vector<int>{1}, "solid", true));
    doc.execute(std::make_unique<SetGroupMembershipCommand>(std::vector<int>{1}, "burnable", true)); // already in
    CHECK((node_groups::own(doc.file(), 1) == std::vector<std::string>{"burnable", "solid"}));
    CHECK((node_groups::own(doc.file(), 2) == std::vector<std::string>{"burnable"}));
    CHECK(doc.text().find(R"("groups": ["burnable", "solid"])") != std::string::npos);

    doc.execute(std::make_unique<SetGroupMembershipCommand>(std::vector<int>{2}, "burnable", false));
    CHECK(node_groups::own(doc.file(), 2).empty());
    CHECK(doc.text().find(R"({ "name": "Gate", "type": "Node2D", "parent": "." })") != std::string::npos); // no key

    while (doc.undo())
        ;
    CHECK(doc.text() == before);
}

TEST(node_groups_of_an_instance_come_from_its_scenes)
{
    SceneDocument doc;
    std::string error;
    CHECK(doc.loadText("level.scene.json", LEVEL, error));
    CHECK((node_groups::fromInstance(doc.file(), 3, source) == std::vector<std::string>{"green", "burnable", "light"}));
    CHECK((node_groups::own(doc.file(), 3) == std::vector<std::string>{"light"}));
    CHECK(node_groups::fromInstance(doc.file(), 1, source).empty()); // not an instance
}

TEST(node_groups_names)
{
    CHECK(node_groups::problem("burnable").empty());
    CHECK(node_groups::problem("enemy boss").empty());
    CHECK(!node_groups::problem("").empty());
    CHECK(!node_groups::problem(" x").empty());
}
