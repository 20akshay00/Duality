// The editor's view of the running game (editor/project/builds/remote_scene.h): what it asks, when,
// and what it keeps from the answers.

#include "editor/project/builds/remote_scene.h"
#include "tests/check.h"

using OrderedJson = nlohmann::ordered_json;

namespace {

const char *TREE = R"({"tree":[{"id":1,"name":"Level","type":"Node2D","engine":"Main","children":[
                       {"id":2,"name":"Guard","type":"Enemy","children":[]}]}]})";

bool asks(const std::vector<std::string> &requests, const char *what)
{
    for (const std::string &r : requests)
        if (OrderedJson::parse(r)["ask"] == what)
            return true;
    return false;
}

} // namespace

TEST(the_remote_tree_is_asked_for_again_only_once_answered_and_after_its_interval)
{
    RemoteScene remote;
    CHECK(asks(remote.requests(0), "tree"));
    CHECK(remote.requests(1000).empty()); // still out: a slow game isn't flooded
    remote.receive(TREE);
    CHECK(remote.hasTree());
    CHECK(remote.roots()[0].engine == "Main");
    CHECK(remote.roots()[0].children[0].name == "Guard");
    CHECK(remote.requests(RemoteScene::TREE_MILLIS - 1).empty()); // answered for the request made at 0
    CHECK(asks(remote.requests(RemoteScene::TREE_MILLIS), "tree"));
    // An answer that never comes is given up on.
    CHECK(remote.requests(RemoteScene::TREE_MILLIS + 10).empty());
    CHECK(asks(remote.requests(RemoteScene::TREE_MILLIS + RemoteScene::ANSWER_TIMEOUT_MILLIS + 1), "tree"));
}

TEST(the_selected_remote_node_shows_its_last_answer)
{
    RemoteScene remote;
    remote.requests(0);
    remote.receive(TREE);
    remote.select(2);
    CHECK(remote.selectedPath() == "Level/Guard");
    const std::vector<std::string> r = remote.requests(1);
    CHECK(asks(r, "node"));
    CHECK(!remote.selectedValues());
    remote.receive(R"({"node":2,"type":"Enemy","values":{"brain":"Chase","speed":1.5},"readOnly":["texture"]})");
    CHECK(remote.selectedValues()->values["brain"] == "Chase");
    CHECK(remote.selectedValues()->readOnly.count("texture") == 1);

    // An answer about the node selected before is dropped.
    remote.select(1);
    remote.receive(R"({"node":2,"type":"Enemy","values":{"brain":"Patrol"}})");
    CHECK(!remote.selectedValues());

    remote.receive(R"({"node":1,"gone":true})");
    CHECK(remote.selectedValues()->gone);
}

TEST(a_refused_remote_edit_stays_shown_until_the_next_edit)
{
    RemoteScene remote;
    remote.select(2);
    remote.requests(0);
    remote.set("speed", "fast");
    const std::vector<std::string> r = remote.requests(1);
    CHECK(asks(r, "set"));
    CHECK(!asks(r, "node")); // the edit's answer brings the values
    remote.receive(R"({"node":2,"type":"Enemy","values":{"speed":1.5},"edited":"speed","error":"expected a number"})");
    CHECK(remote.selectedValues()->error == "expected a number");
    remote.receive(R"({"node":2,"type":"Enemy","values":{"speed":1.5}})"); // a refresh
    CHECK(remote.selectedValues()->error == "expected a number");
    remote.set("speed", 2);
    remote.requests(500);
    remote.receive(R"({"node":2,"type":"Enemy","values":{"speed":2},"edited":"speed"})");
    CHECK(remote.selectedValues()->error.empty());
    CHECK(remote.selectedValues()->values["speed"] == 2);

    remote.clear(); // Play ended
    CHECK(!remote.hasTree());
    CHECK(remote.selected() == 0);
}

TEST(a_restart_returns_to_the_scenes_and_window_the_game_last_reported)
{
    RemoteScene remote;
    CHECK(!remote.place());
    remote.receive(R"({"scenes":["level2","map"],"window":[-1200,40,768,1152]})");
    CHECK((remote.place()->hostArguments() ==
           std::vector<std::string>{"--scene", "level2", "--scene-other", "map", "--window", "-1200", "40", "768", "1152"}));
    CHECK(!remote.hasTree()); // not an answer to anything asked
    // Two players' session ends with the restart, so their scene isn't kept.
    CHECK((remote.place()->hostArguments(true) ==
           std::vector<std::string>{"--window", "-1200", "40", "768", "1152"}));

    remote.receive(R"({"scenes":["level3"],"window":[0,0,0,0]})"); // sent before the window opened
    CHECK((remote.place()->hostArguments() == std::vector<std::string>{"--scene", "level3"}));
    remote.receive(R"({"scenes":[]})"); // a scene built in code: the start scene again
    CHECK(remote.place()->hostArguments().empty());

    remote.clear();
    CHECK(!remote.place());
}
