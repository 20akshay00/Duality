// RemoteScene: the running game as the editor sees it during Play on the PC host (F12b, Godot's
// Remote tree): its node trees (nodes made at run time included), the selected node's values, and
// live edits to them. Plain C++, tested: the app passes the game's answers in (receive) and sends
// what requests() returns (GameRunner::sendRemote); the messages are in
// duality/pc_tools/remote_messages.h. Edits change the running game only; they end with Play.
//
// The game is asked again once each answer is in, at most every TREE_MILLIS for the tree and
// NODE_MILLIS for the selected node's values, so a slow or paused game is never flooded.
#pragma once
#include "third_party/nlohmann/json.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <vector>

struct RemoteNode
{
    uint64_t id = 0; // the node's address in the game: stable while it lives
    std::string name, type;
    std::string engine; // a root's engine ("Main", "Sub"); "" below the roots
    std::vector<RemoteNode> children;
};

// The selected node's values, as its last answer gave them.
struct RemoteNodeValues
{
    std::string type;
    nlohmann::ordered_json values = nlohmann::ordered_json::object(); // property -> as a scene file says it
    std::set<std::string> readOnly; // shown, not editable while the game runs (resources, node paths)
    bool gone = false;              // it left the tree (or was freed)
    std::string error;              // why the last live edit was refused, "" when it was set
};

// Where the running game is: what a restart returns to.
struct GamePlace
{
    std::vector<std::string> scenes;          // the main engine's scene, then the sub's; none: built in code
    std::optional<std::array<int, 4>> window; // x, y, width, height on the desktop
    // The PC host's arguments that start it there (--scene, --scene-other, --window).
    // With two players only the window: a restart ends their wireless session, so they begin where Play did.
    std::vector<std::string> hostArguments(bool twoPlayers = false) const;
};

class RemoteScene
{
public:
    static constexpr uint64_t TREE_MILLIS = 500, NODE_MILLIS = 100;
    // An answer not back by then is given up on, and asked again (a game that dropped it).
    static constexpr uint64_t ANSWER_TIMEOUT_MILLIS = 3000;

    // The request lines to send now (`nowMillis`: any clock in milliseconds).
    std::vector<std::string> requests(uint64_t nowMillis);
    // One answer line from the game, without its mark.
    void receive(const std::string &answer);
    // Play ended: everything is forgotten.
    void clear();

    void select(uint64_t id);
    uint64_t selected() const { return selected_; } // 0: none
    // A live edit of the selected node, sent with the next requests().
    void set(const std::string &property, const nlohmann::ordered_json &value);

    // Where the game last said it was; nullopt until it has.
    const std::optional<GamePlace> &place() const { return place_; }

    bool hasTree() const { return hasTree_; }
    const std::vector<RemoteNode> &roots() const { return roots_; }
    // The selected node's values once the game has answered for it.
    const std::optional<RemoteNodeValues> &selectedValues() const { return values_; }
    // The selected node's path from its root ("Level/Wizard"), "" if it isn't in the last tree.
    std::string selectedPath() const;

private:
    std::vector<RemoteNode> roots_;
    bool hasTree_ = false;
    std::optional<GamePlace> place_;
    uint64_t selected_ = 0;
    std::optional<RemoteNodeValues> values_;
    std::vector<std::string> edits_; // set requests not yet sent
    // When the last request of each kind was sent; when the last answered one had been sent.
    uint64_t treeAsked_ = 0, nodeAsked_ = 0, treeAnswered_ = 0, nodeAnswered_ = 0;
    bool treeOut_ = false, nodeOut_ = false;
    bool newSelection_ = false; // asked about at once, not after NODE_MILLIS
};
