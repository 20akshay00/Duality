// PlatformOnLeave: a property of CharacterBody2D and CharacterBody3D, in the one folder below both.

#pragma once

#include "duality/nodes/object/registry.h"

#include <cstdint>

/// What a character keeps of a moving platform's speed when it jumps or walks off.
enum class PlatformOnLeave : uint8_t
{
    /// All of it.
    Add,
    /// All but a downward part, so a sinking lift doesn't shorten a jump.
    AddUpward,
    /// Nothing.
    DoNothing,
};

DL_ENUM(PlatformOnLeave,
        DL_ENUM_VALUE(PlatformOnLeave, Add),
        DL_ENUM_VALUE(PlatformOnLeave, AddUpward),
        DL_ENUM_VALUE(PlatformOnLeave, DoNothing))
