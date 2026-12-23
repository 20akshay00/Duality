// keptSceneFile: another scene's file, read from its text once and kept. The panels ask about
// instanced scenes every frame (an instance's values, its insides, its groups), each time through a
// SceneTextSource; reading the JSON again each time cost more than the rest of those questions.
//
// Kept by the scene's name with the text it was read from. Each ask compares the text whole (far
// cheaper than reading it), so a scene changed by a command, an undo or another program is read
// again without anyone saying so. One table for the editor's main thread; not for other threads.

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h"

#include <memory>
#include <string>

// `text` read as a scene file: the kept one if `name` was last read from the same text. nullptr if
// it isn't a scene file.
std::shared_ptr<const SceneFile> keptSceneFile(const std::string &name, const std::string &text);
