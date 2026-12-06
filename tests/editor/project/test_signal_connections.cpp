// Tests for the Signals panel's model (editor/project/node_types/signal_connections.h) and its two
// commands (connect, disconnect, with undo).

#include "editor/document/value_edits/connect_signal_command.h"
#include "editor/document/value_edits/disconnect_signal_command.h"
#include "editor/project/node_types/signal_connections.h"
#include "tests/check.h"

namespace {

TypeCatalog catalog()
{
    TypeCatalog c;
    std::string error;
    c.load(R"json({ "types": [
        { "name": "Node", "base": "", "signals": [ { "name": "ready", "args": "()" } ], "methods": [] },
        { "name": "Area2D", "base": "Node",
          "signals": [ { "name": "areaEntered", "args": "(Area2D&)" } ], "methods": [] },
        { "name": "Coin", "base": "Area2D", "signals": [],
          "methods": [ { "name": "onTouch", "args": "(Area2D&)" }, { "name": "reset", "args": "()" } ] }
    ] })json",
           "", error);
    return c;
}

SceneFile sceneWithConnections()
{
    SceneFile f;
    std::string error;
    readSceneFile(R"json({ "nodes": [ { "name": "Root", "type": "Coin" }, { "name": "Hit", "type": "Area2D", "parent": "." } ],
                       "connections": [
                         { "from": ".", "signal": "areaEntered", "to": ".", "method": "onTouch" },
                         { "from": "Hit", "signal": "areaEntered", "to": ".", "method": "onTouch" } ] })json",
                  f, error);
    return f;
}

} // namespace

TEST(signal_connections_are_found_by_node)
{
    const SceneFile f = sceneWithConnections();
    CHECK(connectionNodePath("") == "." && connectionNodePath("Level/Coin") == "Level/Coin");
    CHECK(connectionsFrom(f, "") == std::vector<int>{0});
    CHECK(connectionsFrom(f, "Hit", "areaEntered") == std::vector<int>{1});
    CHECK(connectionsFrom(f, "Hit", "ready").empty());
    CHECK((connectionsTo(f, "") == std::vector<int>{0, 1}));
}

TEST(signal_connections_list_inherited_members_and_fitting_methods)
{
    const TypeCatalog c = catalog();
    const std::vector<CatalogMember> signals = allSignals(c, "Coin");
    CHECK(signals.size() == 2 && signals[0].name == "areaEntered" && signals[1].name == "ready");
    const std::vector<CatalogMember> fit = methodsFitting(c, "Coin", "(Area2D&)");
    CHECK(fit.size() == 1 && fit[0].name == "onTouch");
    CHECK(methodsFitting(c, "Coin", "()").size() == 1);
}

TEST(signal_connections_write_method_stubs)
{
    CHECK(methodStub("onTouch", "(Area2D&)") == "void onTouch(Area2D &area2D)\n{\n}");
    CHECK(methodStub("onScore", "(int, fx12)") == "void onScore(int value, fx12 value2)\n{\n}");
    CHECK(methodStub("onReady", "()") == "void onReady()\n{\n}");
}

TEST(connect_and_disconnect_commands_undo)
{
    SceneFile f = sceneWithConnections();
    ConnectSignalCommand connect("Hit", "ready", ".", "reset");
    connect.apply(f);
    CHECK(f.connections.size() == 3 && f.connections[2].value["method"] == "reset");
    connect.revert(f);
    CHECK(f.connections.size() == 2);

    DisconnectSignalCommand disconnect(0);
    disconnect.apply(f);
    CHECK(f.connections.size() == 1 && f.connections[0].value["from"] == "Hit");
    CHECK(disconnect.label() == "Disconnect areaEntered");
    disconnect.revert(f);
    CHECK(f.connections.size() == 2 && f.connections[0].value["from"] == ".");
}
