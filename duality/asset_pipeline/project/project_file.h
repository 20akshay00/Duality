// ProjectFile: a game's settings, in project.json next to its Makefile. PC only
// (duality/asset_pipeline/). The editor edits it (docs/editor-plan.md, section 4.7); the
// build reads it through `dlproject`, which writes build/project.mk for duality.mk.
//
//     {
//       "name": "platformer",               // the ROM's file name, and the save folder's (required)
//       "title": "Duality: Platformer",     // shown in the DS menu (required)
//       "subtitle": "Tile maps test game",  // optional
//       "author": "someone",                // optional
//       "startScene": "world",              // optional with one scene
//       "startSceneOther": "inventory",     // optional: a one-screen scene on the other screen
//       "icon": "icon.bmp",                 // optional: 32x32 BMP or PNG, 16 colours; default duality's
//       "lowProcessorMode": true,           // optional: skip frames where nothing changes (idle_frames.h)
//       "collisionLayers": ["world", "player", "coins"], // optional: names of layer bits 1, 2, ... (at most 32)
//       "meshLayers": ["world", "cave"],    // optional: the same for meshes and the lights that light them
//       "screenPlan": { "BG2": "Image Sky" }, // optional: the scenes' screen plan (tools/screen_plan_file.h)
//       "vramRecipe": "3D",                   // optional: the scenes' VRAM recipe (tools/vram_recipe_file.h)
//       "link": "receiver",                   // optional: dlreceive only (docs/learning/remote-run.html, R3b)
//       "limits": { "sceneMemory": 262144 }   // optional: engine limits other than the default
//     }                                       // (engine_limits_table.h; the build passes -DDL_...)
//
// Comments are allowed; those before the opening brace are kept when the editor writes
// the file (writeProjectFile). A variable set on make's command line still wins
// (`build START_SCENE=level3`), as before.

#pragma once

#include "duality/asset_pipeline/project/screen_plan_file.h"
#include "duality/asset_pipeline/project/vram_recipe_file.h"

#include <map>
#include <string>
#include <vector>

struct ProjectFile
{
    std::string name, title, subtitle, author, startScene, icon;
    // A one-screen (Single) scene loaded on the screen startScene (also Single) leaves free
    // (scene_stage.h); "" for none.
    std::string startSceneOther;
    std::vector<std::string> collisionLayers; // [0] names bit 1 (value 1), [1] bit 2 (value 2), ...
    std::vector<std::string> meshLayers;      // MeshInstance3D.layers' and DirectionalLight3D.lightCullMask's
    // "console": "DS" (the default: runs on a DS and a DSi, sized for the DS's 4 MB) or "DSi"
    // (DSi only: the program and its data may use the DSi's 16 MB).
    std::string console = "DS";
    // "lowProcessorMode": true starts the game with idle frames on (nodes/tree/idle_frames.h): a frame in
    // which nothing changes is skipped, saving battery. Off by default.
    bool lowProcessorMode = false;
    // "link": "" (the default: the Wi-Fi link only in debug builds, DEBUG=1) or "receiver" (every
    // build has the link and acts as dlreceive, the program that receives builds and starts them;
    // docs/learning/remote-run.html, R3b). Not shown in the editor: only dlreceive's project sets it.
    std::string link;
    bool hasScreenPlan = false;               // "screenPlan": the scenes' default plan
    ScreenPlanSpec screenPlan;
    bool hasVramRecipe = false;               // "vramRecipe": the scenes' default recipe (else 2D)
    VramRecipe vramRecipe = VramRecipe::twoD();
    // "limits": engine limits by key (EngineLimit::key), only those set; the rest keep their default.
    std::map<std::string, int> limits;
    std::string leadingComment;              // the text before '{', kept as written ("" for none)
};

constexpr int MAX_LAYER_NAMES = 32; // a layer list is one number's bits

// Reads project.json's text. False, with every problem in `errors`, if it isn't valid.
bool readProjectFile(const std::string &text, ProjectFile &out, std::vector<std::string> &errors);

// The problems with settings (as readProjectFile reports them), for the editor's fields.
void checkProjectFile(const ProjectFile &project, std::vector<std::string> &errors);

// project.json's text: the leading comment, then the settings in the order above, the
// empty optional ones left out (and unnamed collision layers at the end).
std::string writeProjectFile(const ProjectFile &project);

// An engine limit's value for this game: the one set, else the default.
int projectLimit(const ProjectFile &project, const std::string &key);

// The settings as Makefile assignments (`NAME := ...`), escaped for make. They
// replace what a Makefile set before; the command line still wins over them.
std::string projectMakefile(const ProjectFile &project);
