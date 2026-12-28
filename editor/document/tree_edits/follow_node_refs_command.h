// FollowNodeRefsCommand: a command that moves or renames nodes, and with it, as one undo step, the
// NodeRef values that name them. SceneDocument::execute wraps such commands in it, so no command
// (and nobody who makes one) handles NodeRefs itself.
//
// A NodeRef value is a path relative to the node holding it ("../sun"), so it goes stale when either
// end moves. Each is read as a path from the root before the command, both ends are taken through
// the command's pathAfter, and the value is written again only if it no longer leads to its node.
// Values in a node's props and in an instance's overrides follow; one that led nowhere before stays
// as it is (the converter reports it).
//
// Which properties are NodeRefs depends on the game's types, which this layer doesn't know: the app
// answers through NodeRefSource.

#pragma once

#include "editor/document/scene_queries/instance_paths.h"
#include "editor/document/undo/scene_command.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

struct NodeRefSource
{
    // Whether `property` of node type `type` is a NodeRef. None: values don't follow.
    std::function<bool(const std::string &type, const std::string &property)> isNodeRef;
    SceneTextSource scenes; // instanced scenes, for the types of what is inside them
};

class FollowNodeRefsCommand : public SceneCommand
{
public:
    FollowNodeRefsCommand(std::unique_ptr<SceneCommand> command, NodeRefSource source)
        : command_(std::move(command)), source_(std::move(source))
    {
    }

    void apply(SceneFile &file) override;
    void revert(SceneFile &file) override;
    std::string label() const override { return command_->label(); }
    int selectAfter() const override { return command_->selectAfter(); }
    bool movesNodes() const override { return true; }
    std::string pathAfter(const std::string &path) const override { return command_->pathAfter(path); }

private:
    struct Rewritten
    {
        int node;           // its index after the command
        std::string inner;  // the node inside the instance `node` is, "" for the node itself
        std::string property, before;
    };

    std::unique_ptr<SceneCommand> command_;
    NodeRefSource source_;
    std::vector<Rewritten> rewritten_;
};
