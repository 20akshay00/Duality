// The table's measures, which models/pond_blender.py draws (16 pixels to its unit). It is as wide as a
// screen and as tall as both, without the gap between them: player 0's goal is at the bottom, at y 366,
// and player 1's at the top.

#pragma once

#include "duality/core/math/linalg/vector2.h"

namespace table {

inline constexpr int WIDTH = 256, HEIGHT = 384, MIDDLE = HEIGHT / 2;
inline constexpr int GOAL_LINE = 18; // how far each goal line is from the table's end

// The place as player 0 sees it, who sees the table as it is, or as player 1 does, from the other side.
// It is its own inverse, so it also brings what a player touches back to the table.
constexpr Vector2 fromSideOf(int player, Vector2 at)
{
    return player == 0 ? at : Vector2{WIDTH, HEIGHT} - at;
}

} // namespace table
