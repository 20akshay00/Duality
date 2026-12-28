// Paths in a scene file's node list (scene_converter.h: a node's "parent" is "." for the
// root's children, else the parent's path from the root), and the edits that keep them
// consistent when nodes move. Plain functions over a SceneFile, used by the commands
// that change the tree (add, delete, duplicate, move, rename).
//
// The list is in file order, a parent before its children; a node's children are in
// the order they appear (their drawing and processing order). A subtree's entries need
// not be next to each other in a hand-written file, so these work with index lists.

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h"

#include <optional>
#include <string>
#include <vector>

namespace scene_paths {

std::string nameOf(const SceneFile &file, int node);
std::string pathOf(const SceneFile &file, int node); // "" for the root
int find(const SceneFile &file, const std::string &path); // -1 if none
// Which node of the file a path in the running scene belongs to: the node itself (`inner`
// ""), or the instance it is inside, with the rest of the path. -1 if none.
int owner(const SceneFile &file, const std::string &path, std::string &inner);
std::vector<int> children(const SceneFile &file, int node);
// The entries whose "parent" is `parentPath` ("" the root). A path inside an instance
// ("walker/Skeleton3D", Godot's editable children) gives the nodes this file adds there.
std::vector<int> childrenAt(const SceneFile &file, const std::string &parentPath);
// The path of a place a node can be added: node `node` itself (`inner` ""), or a node inside
// that instance ("walker" + "Skeleton3D" -> "walker/Skeleton3D"). "" for the root.
std::string placePath(const SceneFile &file, int node, const std::string &inner);
std::vector<int> subtree(const SceneFile &file, int node); // the node and its descendants, file order
bool isInside(const std::string &path, const std::string &ancestor); // path == ancestor or below it
// The path from the node at `from` to the one at `to` (both from the root), as NodeRefs and keyframe
// tracks write it: "../gun", "." for the node itself.
std::string relativePath(const std::string &from, const std::string &to);
// Back: where `relative` leads from the node at `from`, as a path from the root. nullopt if it goes
// above the root.
std::optional<std::string> pathFrom(const std::string &from, const std::string &relative);
// Of `nodes`, those not inside another of them (a branch counts once), in file order.
std::vector<int> outermost(const SceneFile &file, std::vector<int> nodes);
// `path` moved from `from` to `to` (itself or below it); other paths unchanged.
std::string moved(const std::string &path, const std::string &from, const std::string &to);

// `base`, or base2, base3 ... : a name no child of `parent` has (but `except`).
std::string uniqueChildName(const SceneFile &file, int parent, const std::string &base, int except = -1);
// The same at a parent path (childrenAt); `alsoTaken`: names the parent has besides the file's
// (an instance's own nodes there).
std::string uniqueChildNameAt(const SceneFile &file, const std::string &parentPath, const std::string &base,
                              int except = -1, const std::vector<std::string> &alsoTaken = {});

// Every "parent" (of entries `except` excluded) and connection end at or below `from`
// now names the same node at or below `to`.
void movePaths(SceneFile &file, const std::string &from, const std::string &to, const std::vector<int> &except = {});

// Where a new child of `parent` goes in the list so it is the `position`-th child
// (-1: the last): the index to insert it at.
int insertionIndex(const SceneFile &file, int parent, int position = -1);
// The same at a parent path (childrenAt); inside an instance the first goes after the instance.
int insertionIndexAt(const SceneFile &file, const std::string &parentPath, int position = -1);

// The node, then its ancestors up to the root (empty for an index outside the file).
std::vector<int> selfAndAncestors(const SceneFile &file, int node);

} // namespace scene_paths
