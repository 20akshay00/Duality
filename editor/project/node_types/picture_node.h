// The node a picture becomes when it's dropped on the canvas or in the scene tree: a Background2D for art
// that is a background (larger than 64x64), which a Sprite2D stops the game with, else a Sprite2D.
//
// Plain C++ (no SDL, no ImGui), tested in tests/editor/project/.

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h" // OrderedJson

#include <string>

class Texture;

// A scene file's entry for a node that shows `art`, its texture `name` (nullptr if it isn't loaded).
OrderedJson pictureNode(const std::string &name, const Texture *art);
