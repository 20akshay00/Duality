// SceneData: one scene in binary form (scene_format.h), and the list of all
// scenes in the program.
//
// The converter (step 1d-3) turns each scenes/*.scene.json into a byte array
// in a generated .cpp, registered with DL_SCENE:
//
//     static const uint8_t level1_bytes[] = { 0x44, 0x4c, 0x53, 0x43, ... };
//     DL_SCENE(level1, level1_bytes);
//
// The bytes must outlive every node loaded from them: node names and NodeRef
// paths point into them rather than being copied. Static arrays (the ROM) do.

#pragma once

#include "duality/platform/screen_plan.h"
#include "duality/platform/display_state.h"

#include <cstdint>

struct SceneData
{
    const char *name;
    const uint8_t *bytes;
    uint32_t size;
};

// How much of the DS a scene takes (its file's "layout"; scene_stage.h).
enum class SceneLayout : uint8_t
{
    Dual,   // both screens, one world: the bottom screen at world y 256 (the default)
    Single, // one screen, its own world from (0, 0): which screen is chosen when it's loaded
};

// A scene's settings, from its file's header (scene_format.h).
struct SceneSettings
{
    SceneLayout layout = SceneLayout::Dual;
    Screen screen = Screen::Top; // a Single scene's screen when none is given (Play, the start scene)
    ScreenPlan plan = ScreenPlan::standard(); // its screens' plan (its own, or the project's)
    // The VRAM recipe it wants (its own, or the project's): applied while it is the main engine's scene.
    VramRecipe recipe = VramRecipe::twoD();
};
SceneSettings sceneSettings(const SceneData &scene); // scene_loader.cpp

namespace scenes {

struct Registrar
{
    const SceneData *scene;
    const Registrar *next;
    // The loader's check, kept after a scene's first load (scene_loader.cpp, checkedMemory): its
    // memory figure, for the bytes it was made from. A PC host reload gives new bytes, so a new check.
    mutable const uint8_t *checkedBytes = nullptr;
    mutable uint32_t checkedMemory = 0;
    explicit Registrar(const SceneData &scene);
};

const Registrar *first(); // walk with ->next
const SceneData *find(const char *name); // nullptr if there's no such scene
const SceneData *find(uint32_t id);      // by core::hashName(name), as scene files store it

} // namespace scenes

#define DL_SCENE(name, bytes)                                                       \
    static const ::SceneData dlScene_##name{#name, bytes, uint32_t(sizeof(bytes))}; \
    static ::scenes::Registrar dlSceneRegistrar_##name{dlScene_##name}
