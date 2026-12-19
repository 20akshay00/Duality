// Renaming a key of strings.csv in the scenes that use it (docs/game-features-plan.md, F9): a Label
// whose text is the old key gets the new one, so the game keeps showing the same text.
//
// The same commands serve an open scene (handed to its SceneDocument, so undo sees them) and a scene
// file on disk (applied to the file read, then written). Code is never edited: keyLiterals finds
// the places in source/ that still name the old key, for the Output.
#pragma once

#include "editor/document/undo/command_group.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

// One command setting "text" to `newKey` wherever a node's own text is `oldKey` (its type a Label's,
// by `isLabelType`), or an instance's override of an inner node's text is; nullptr if none is.
std::unique_ptr<CommandGroup> keyRenameCommand(const SceneFile &file, const std::string &oldKey,
                                               const std::string &newKey,
                                               const std::function<bool(const std::string &type)> &isLabelType);

// The scene files under `folder`/scenes using `oldKey`, rewritten to `newKey`, except those in `skip`
// (open in the editor: the caller edits those through their documents). Returns the names of the
// scenes changed; files that can't be read or written go to `errors`.
std::vector<std::string> renameKeyInSceneFiles(const std::string &folder, const std::string &oldKey,
                                               const std::string &newKey,
                                               const std::function<bool(const std::string &type)> &isLabelType,
                                               const std::vector<std::string> &skip,
                                               std::vector<std::string> &errors);

// Where the game's code names `key` in a string literal ("source/menu.h:12"), for the Output.
std::vector<std::string> keyLiterals(const std::string &folder, const std::string &key);
