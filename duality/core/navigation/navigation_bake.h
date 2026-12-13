// NavigationBake: a NavigationRegion3D's baked grid as the ROM holds it (G12b). The scene run
// (asset_pipeline/navigation/) bakes each region of each scene on the PC and writes one into the
// generated scenes.cpp, named "<scene>:<the region's path from the scene's root>"; the region finds
// its own by that name's hash when it enters the tree. The editor bakes in memory and hands the
// result to the region instead (NavigationRegion3D::useBake).
//
// Cells are in NavigationHeightGrid's layout (rows a power of two apart), so `heights` is used where
// it lies and only `flags` is copied into RAM (setBlocked writes it).

#pragma once

#include "duality/core/math/scalar/fixed.h"

#include <cstdint>

struct NavigationBake
{
    const char *name; // "play:Navigation"
    uint32_t id;      // core::hashName(name)
    int width, height; // cells along x and z
    fx12 floorY;       // the lowest floor, in metres above the region's position
    fx12 heightStep;   // metres per height unit
    const uint8_t *heights; // (height << strideShift(width)) bytes
    const uint8_t *flags;   // the same; nav_cell::WALKABLE / FLYABLE

    static const NavigationBake *find(uint32_t id);
};

// A bake's entry: the generated scenes.cpp makes one per bake. It joins the list
// NavigationBake::find searches while it lives.
class NavigationBakeEntry
{
public:
    explicit NavigationBakeEntry(const NavigationBake &bake);
    NavigationBakeEntry(const NavigationBakeEntry &) = delete;
    NavigationBakeEntry &operator=(const NavigationBakeEntry &) = delete;
    ~NavigationBakeEntry();

    const NavigationBake &bake() const { return *bake_; }
    NavigationBakeEntry *next() const { return next_; }

private:
    const NavigationBake *bake_;
    NavigationBakeEntry *next_ = nullptr;
};
