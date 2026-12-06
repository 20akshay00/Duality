// Lock and group: how the canvas treats a node, saved on its entry in the scene file and
// ignored by the game (the scene converter only checks they're true or false).
//
//   "locked": true    the canvas doesn't pick or move it, nor anything under it; the tree and
//                     the Inspector still select and edit it
//   "grouped": true   a click on the canvas on anything under it selects it (its children
//                     stay selectable in the tree)

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h"

enum class CanvasFlag : unsigned char
{
    Locked,
    Grouped,
};

namespace canvas_flags {

const char *key(CanvasFlag flag); // "locked", "grouped"
bool has(const SceneFile &file, int node, CanvasFlag flag); // on the node's own entry
bool locked(const SceneFile &file, int node);               // it or one of its ancestors
// What a canvas click on `node` selects: its outermost grouped ancestor (or itself, grouped), else `node`.
int groupOf(const SceneFile &file, int node);

} // namespace canvas_flags
