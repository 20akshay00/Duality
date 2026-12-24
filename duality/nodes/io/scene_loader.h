// The scene loader: turns SceneData (binary) into live nodes in scene memory.
//
//   1. Check: read every record, look up every type and property in the
//      registry, check value sizes, enum values and textures, and add up the
//      memory needed. Anything wrong stops here with the scene and node named,
//      BEFORE anything is constructed. So does not enough scene memory.
//   2. Build: construct each node in scene memory (placement new via the
//      registry), name it, set its properties, add it to its parent.
//   3. Resolve every NodeRef (the whole tree exists now), then make the
//      scene's signal connections (also checked in step 1).
//
// The result is a detached tree: the caller (SceneTree) makes the root the
// tree's root, which is when onEnterTree() and ready() run.
//
// Walkthrough: docs/learning/scenes.html, section 4.

#pragma once

#include "duality/core/memory/bump_allocator.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/io/scene_data.h"

struct LoadedScene
{
    const SceneData *scene = nullptr;
    Node *root = nullptr;
    Node **nodes = nullptr; // in construction order (inside scene memory)
    int count = 0;
};

// Pass 1 alone: checks the scene (panicking on any problem, as loadScene does)
// and reports what loading it takes. A ScenePool sizes its slots with this.
struct SceneInfo
{
    size_t memory = 0;                // bytes loadScene needs at most, from any start address
    const TypeInfo *rootType = nullptr;
    int nodeCount = 0;
    int connectionCount = 0;
};
SceneInfo checkScene(const SceneData &scene);

// `checked`: this scene's checkScene() result from earlier, to skip pass 1
// (ScenePool checks once in init; scene data never changes while in use).
// Without it, a registered scene (scenes::Registrar) is checked at its first load only.
LoadedScene loadScene(const SceneData &scene, BumpAllocator &memory, const SceneInfo *checked = nullptr);

// Runs every node's destructor, last constructed first. The nodes must already
// be out of the scene tree. Doesn't reset the memory; the caller does.
void destroyScene(const LoadedScene &loaded);
