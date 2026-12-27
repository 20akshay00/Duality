// The PC host's answers to the editor's Remote tree (pc_tools/remote_answers.h).

#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/text/rich_text_label.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/pc_tools/remote_answers.h"
#include "tests/check.h"
#include <cstring>

using json = nlohmann::json;

namespace {

json ask(const remote_answers::SceneRoots &roots, const json &request)
{
    return json::parse(remote_answers::answer(roots, request.dump()));
}

uint64_t idOf(const Node &node) { return uint64_t(reinterpret_cast<uintptr_t>(&node)); }

bool contains(const json &list, const char *name)
{
    for (const json &n : list)
        if (n == name)
            return true;
    return false;
}

} // namespace

TEST(the_remote_tree_lists_both_engines_nodes_with_their_ids)
{
    Node3D level, wizard;
    Label score;
    level.setName("Level");
    wizard.setName("Wizard");
    score.setName("Score");
    level.addChild(wizard);

    const json a = ask({&level, &score}, {{"ask", "tree"}});
    CHECK(a["tree"].size() == 2);
    CHECK(a["tree"][0]["engine"] == "Main");
    CHECK(a["tree"][0]["name"] == "Level");
    CHECK(a["tree"][0]["children"][0]["name"] == "Wizard");
    CHECK(a["tree"][0]["children"][0]["type"] == "Node3D");
    CHECK(a["tree"][0]["children"][0]["id"].get<uint64_t>() == idOf(wizard));
    CHECK(a["tree"][1]["engine"] == "Sub");
    CHECK(a["tree"][1]["type"] == "Label");
}

TEST(a_remote_node_answers_with_every_property_as_a_scene_file_writes_it)
{
    Node3D level, wizard;
    level.addChild(wizard);
    wizard.position = Vector3{fx12(2.5), fx12(1), fx12(-0.25)};
    wizard.visible = false;

    const json a = ask({&level, nullptr}, {{"ask", "node"}, {"id", idOf(wizard)}});
    CHECK(a["type"] == "Node3D");
    CHECK(a["values"]["position"] == json::array({2.5, 1.0, -0.25}));
    CHECK(a["values"]["visible"] == false);
    CHECK(!a.contains("error"));
}

TEST(a_live_edit_sets_a_value_through_the_registry)
{
    Node3D level, wizard;
    Label score;
    level.addChild(wizard);
    level.addChild(score);

    json a = ask({&level, nullptr}, {{"ask", "set"}, {"id", idOf(wizard)}, {"property", "position"}, {"value", {1, 2, 3}}});
    CHECK(!a.contains("error"));
    CHECK(wizard.position == (Vector3{fx12(1), fx12(2), fx12(3)}));
    CHECK(a["values"]["position"] == json::array({1.0, 2.0, 3.0})); // the answer shows the new value

    ask({&level, nullptr}, {{"ask", "set"}, {"id", idOf(wizard)}, {"property", "rotation"}, {"value", {0, 90, 0}}});
    CHECK(wizard.rotation.y == 8192); // a quarter turn

    ask({&level, nullptr}, {{"ask", "set"}, {"id", idOf(score)}, {"property", "text"}, {"value", "caf\u00e9"}});
    CHECK(std::strcmp(score.text(), "caf\xe9") == 0); // the fonts' Latin-1
}

TEST(a_live_edit_says_why_it_was_refused)
{
    Node3D level;
    RichTextLabel story;
    level.addChild(story);

    json a = ask({&level, nullptr}, {{"ask", "set"}, {"id", idOf(level)}, {"property", "position"}, {"value", "up"}});
    CHECK(a["error"] == "expected [x, y, z]");
    CHECK(a["values"]["position"] == json::array({0.0, 0.0, 0.0})); // unchanged, still answered

    a = ask({&level, nullptr}, {{"ask", "set"}, {"id", idOf(level)}, {"property", "speed"}, {"value", 1}});
    CHECK(a["error"] == "a Node3D has no property 'speed'");

    // A RichTextLabel's text needs its markup baked: shown, not editable.
    a = ask({&level, nullptr}, {{"ask", "node"}, {"id", idOf(story)}});
    CHECK(contains(a["readOnly"], "text"));
    a = ask({&level, nullptr}, {{"ask", "set"}, {"id", idOf(story)}, {"property", "text"}, {"value", "hi"}});
    CHECK(a.contains("error"));
}

TEST(a_remote_node_that_left_the_tree_is_gone)
{
    Node3D level;
    const json a = ask({&level, nullptr}, {{"ask", "node"}, {"id", uint64_t(12345)}});
    CHECK(a["gone"] == true);
    CHECK(ask({&level, nullptr}, json("nonsense"))["error"] == "not a request");
}

TEST(nodes_are_found_by_path_and_answer_only_what_is_asked)
{
    Node3D level, wizard;
    Label score;
    wizard.setName("Wizard");
    score.setName("Score");
    level.addChild(wizard);
    wizard.addChild(score);
    const remote_answers::SceneRoots roots{&level, nullptr};

    json a = ask(roots, {{"ask", "node"}, {"path", "Wizard/Score"}, {"properties", {"text", "width"}}});
    CHECK((a["values"] == json{{"text", ""}, {"width", 0}}));
    CHECK(!a.contains("readOnly"));
    CHECK(ask(roots, {{"ask", "node"}, {"path", "."}})["node"].get<uint64_t>() == idOf(level));
    CHECK(ask(roots, {{"ask", "node"}, {"path", "Wizrd"}})["error"] == "no node 'Wizrd'");

    a = ask(roots, {{"ask", "set"}, {"path", "Wizard"}, {"property", "position"}, {"value", {1, 2, 3}}, {"properties", json::array()}});
    CHECK(wizard.position == (Vector3{fx12(1), fx12(2), fx12(3)}));
    CHECK(a["edited"] == "position" && a["values"].empty());
}

TEST(nodes_of_a_type_are_listed_with_those_derived_from_it)
{
    Node3D level, wizard;
    Label score;
    wizard.setName("Wizard");
    score.setName("Score");
    level.addChild(wizard);
    wizard.addChild(score);
    const remote_answers::SceneRoots roots{&level, nullptr};

    json a = ask(roots, {{"ask", "nodes"}, {"type", "Node3D"}, {"properties", {"visible"}}});
    CHECK(a["nodes"].size() == 2);
    CHECK(a["nodes"][0]["path"] == ".");
    CHECK(a["nodes"][1]["path"] == "Wizard" && a["nodes"][1]["values"]["visible"] == true);
    a = ask(roots, {{"ask", "nodes"}, {"type", "Node2D"}});
    CHECK(a["nodes"].size() == 1 && a["nodes"][0]["type"] == "Label" && a["nodes"][0]["path"] == "Wizard/Score");
    CHECK(ask(roots, {{"ask", "nodes"}})["nodes"].size() == 3);
    CHECK(ask(roots, {{"ask", "nodes"}, {"type", "Wizrd"}})["error"] == "no node type 'Wizrd'");
    CHECK(ask(roots, {{"ask", "nodes"}, {"type", "Label"}, {"properties", {"speed"}}})["error"] ==
          "a Label has no property 'speed'");
}

TEST(the_games_place_names_its_scenes_and_its_window)
{
    const json place = json::parse(remote_answers::place({"level2", "map"}, {10, 20, 768, 1152}));
    CHECK((place == json{{"scenes", {"level2", "map"}}, {"window", {10, 20, 768, 1152}}}));
}
