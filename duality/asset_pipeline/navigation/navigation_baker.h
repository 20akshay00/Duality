// The navigation bake (G12b): a NavigationRegion3D's grid from the static bodies around it, on the PC.
// The scene run bakes every region of every scene into the generated scenes.cpp; the editor bakes
// the selected region in memory with the same code. Ideas from Recast (CREDITS.md, "Referenced"):
// a height per cell, a clearance test, walls grown by the agent's radius.
//
// It asks the engine's own physics (PhysicsServer3D, CollisionObject3D::test), so the bake sees the
// shapes and meshes exactly as the game's bodies collide with them. Per cell, through its middle:
//
//   floor     a ray down from 30 m above the region; the first surface no steeper than maxSlope
//             (steeper ones, a roof's pitch or a wall's top edge, are passed through)
//   walkable  a floor, and a capsule of agentRadius from maxStep above it to agentHeight above it
//             touches no body: room to stand, and no wall within the radius (steps up to maxStep
//             don't count as walls)
//   flyable   a ball of agentRadius at flyHeight touches no body
//
// Only StaticBody3Ds on the region's collisionMask count; heights are stored in 255 steps between the
// lowest and highest floor. Overrides (navigation_overrides.h) are applied last.

#pragma once

#include "duality/core/navigation/navigation_bake.h"

#include <cstdint>
#include <string>
#include <vector>

class NavigationRegion3D;
class PhysicsServer3D;

struct BakedNavigation
{
    std::string name; // "play:Navigation"
    int width = 0, height = 0;
    fx12 floorY, heightStep = fx12::fromRaw(1);
    std::vector<uint8_t> heights, flags; // NavigationHeightGrid's layout
    int walkable = 0, flyable = 0;       // cells, for the build's line
    double millis = 0;                   // the bake's time on the PC

    // The runtime form, pointing into this (valid while it lives and is unchanged).
    NavigationBake view() const;
};

// Bakes `region` against the static bodies registered in `physics` (in the region's tree, after a
// propagate() and physics3d().update()). False with `error` set when the overrides can't be read.
bool bakeNavigation(const NavigationRegion3D &region, const PhysicsServer3D &physics, BakedNavigation &out,
                    std::string &error);

// Loads a converted scene (convertScene's bytes) into a tree of its own in editor mode (no game code
// runs), and bakes every NavigationRegion3D in it. Collision meshes must be registered with their
// triangles (RuntimeModels with ModelParts::Meshes). Problems go to `errors` ("Path: message").
std::vector<BakedNavigation> bakeSceneNavigation(const std::string &sceneName, const std::vector<uint8_t> &bytes,
                                                 std::vector<std::string> &errors);

// NavigationRegion3D::bakeMissing for the PC host and the editor: bakes `region` against the tree it is
// in (its static bodies are placed as they entered) and keeps the result for the program's life
// (a region may still point at an earlier bake). Problems are logged; nullptr then.
const NavigationBake *bakeLive(NavigationRegion3D &region);

// The generated C++ for one bake: its arrays, its NavigationBake and its NavigationBakeEntry, with
// names ending in `id` (inside the generated file's unnamed namespace).
std::string navigationBakeToCpp(const BakedNavigation &baked, const std::string &id);
