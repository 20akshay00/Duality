// The PC host's scene files: read at start-up, watched while the game runs.
// Design: docs/learning/pc-host.html, section 4.
//
// Every DIR/NAME.scene.json is converted with the same code as dlscene and
// registered as scene NAME (like DL_SCENE does on the DS). While the game
// runs, poll() checks the files a few times a second:
//
//   file changed, converts fine   its scene's data is replaced; if it's the
//                                 scene running now, it restarts at the end of
//                                 the frame (SceneTree::changeScene)
//   file changed, has errors      the errors are printed and shown over the game
//                                 (errors()); the running scene keeps running
//   new file                      registered as a new scene
//
// Maps (MAPDIR/NAME.tmj) are scenes too: their scenes (layers, objects) are
// converted here as well, so moving objects in Tiled reloads like a scene file.
// Their tiles and tile sets are compiled in (maps.cpp): those need a rebuild.
// A change to any scene converts every scene again, since any of them may
// contain the changed one as an instance.
//
// A change is acted on only once the file has stopped changing for one check,
// so a save that is still being written isn't read half-way.
//
// Old versions' bytes are kept until the program ends: nodes of a running
// scene point into them (names, NodeRef paths). They're a few hundred bytes each.

#pragma once

#include <string>
#include <vector>

namespace scene_files {

// Read and convert every scene file in `dir`, every map in `mapDir` and every model directly
// in `modelDir` (their scenes). Prints problems; returns how many.
int loadAll(const std::string &dir, const std::string &mapDir = "maps", const std::string &modelDir = "models");

std::vector<std::string> names(); // scenes that converted at least once
bool hasErrors(const std::string &name);
std::vector<std::string> running(); // the main engine's scene, then the sub's (none: left out)

void poll();          // once per frame (platform/pc, through pc_tools.cpp); checks every ~1/4 s
void reloadCurrent(); // F5: convert the running scene's file again and restart it

// For the overlay: every current problem, as "file: node: message".
std::vector<std::string> errors();
// A short message after a reload ("reloaded level1"), or "" once it has been shown for a while.
std::string notice();

} // namespace scene_files
