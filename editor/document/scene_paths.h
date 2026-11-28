// Paths in a scene file's node list (scene_converter.h: a node's "parent" is "." for the
// root's children, else the parent's path from the root), and the edits that keep them
// consistent when nodes move. Plain functions over a SceneFile, used by the commands
// that change the tree (add, delete, duplicate, move, rename).
//
// The list is in file order, a parent before its children; a node's children are in
// the order they appear (their drawing and processing order). A subtree's entries need
// not be next to each other in a hand-written file, so these work with index lists.

#pragma once

#include "duality/tools/scene_file.h"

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
std::vector<int> subtree(const SceneFile &file, int node); // the node and its descendants, file order
bool isInside(const std::string &path, const std::string &ancestor); // path == ancestor or below it
// Of `nodes`, those not inside another of them (a branch counts once), in file order.
std::vector<int> outermost(const SceneFile &file, std::vector<int> nodes);
// `path` moved from `from` to `to` (itself or below it); other paths unchanged.
std::string moved(const std::string &path, const std::string &from, const std::string &to);

// `base`, or base2, base3 ... : a name no child of `parent` has (but `except`).
std::string uniqueChildName(const SceneFile &file, int parent, const std::string &base, int except = -1);

// Every "parent" (of entries `except` excluded) and connection end at or below `from`
// now names the same node at or below `to`.
void movePaths(SceneFile &file, const std::string &from, const std::string &to, const std::vector<int> &except = {});

// Where a new child of `parent` goes in the list so it is the `position`-th child
// (-1: the last): the index to insert it at.
int insertionIndex(const SceneFile &file, int parent, int position = -1);

} // namespace scene_paths
