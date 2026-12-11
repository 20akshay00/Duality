// Which nodes are in which groups: one fixed table of {group, node} pairs for the whole program,
// shared by both engines' trees (no heap: a full table panics).
//
// A pair stays while its node exists, in the tree or not, so a node removed and added back keeps
// its groups. Queries (SceneTree::nodesInGroup) skip the nodes that aren't in the asking tree.
// ~Node drops a node's pairs; Node keeps a count of them so most nodes skip the scan.
//
// Pairs are kept in the order they were added (removal shifts the rest down): queries see nodes
// in that order, the same on every run.

#pragma once

#include <cstdint>

class Node;

struct GroupMembership
{
    uint32_t group; // core::hashName of the group's name
    Node *node;
};

struct GroupMemberships
{
    // How many {group, node} pairs fit (8 bytes each). Raise it with -DDL_GROUP_MEMBERSHIPS=...
#ifdef DL_GROUP_MEMBERSHIPS
    static constexpr int CAPACITY = DL_GROUP_MEMBERSHIPS;
#else
    static constexpr int CAPACITY = 128;
#endif

    static void add(Node &node, uint32_t group); // nothing if it is already in
    static void remove(Node &node, uint32_t group); // nothing if it isn't in
    static bool contains(const Node &node, uint32_t group);
    static void removeAll(Node &node);

    static int count() { return count_; }
    static const GroupMembership &at(int i) { return pairs_[i]; }

private:
    inline static GroupMembership pairs_[CAPACITY] = {};
    inline static int count_ = 0;
};
