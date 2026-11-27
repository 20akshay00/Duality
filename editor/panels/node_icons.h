// Node icons: the identity's pixel icons (docs/editor-identity.html, section 5), drawn
// with ImGui's draw list. Each is 16x16 pixels in two tones: 'a' the family colour,
// 'b' the ink at 55 %. They are drawn at whole multiples of a pixel only (1x, 2x ...),
// like the games' sprites, so they stay sharp at any display scale.
//
// A type without an icon of its own uses its nearest base's (a game type, its engine
// base's: Walker shows as a CharacterBody2D). Families colour them, so a tree reads at
// a glance: 2D nodes, physics, GUI, audio, plain nodes.

#pragma once

#include "imgui.h"

#include <string>

class TypeCatalog;

struct PixelIcon
{
    const char *rows[16]; // '.' empty, 'a' main colour, 'b' secondary
    ImU32 colour;         // 'a': the family's colour (0 for UI icons: the caller's)
};

// The icon for a node type ("instance: NAME" and instances: the instance icon).
const PixelIcon &nodeIcon(const std::string &type, const TypeCatalog &catalog);

// UI icons, drawn in the caller's colour.
const PixelIcon &scriptIcon();
const PixelIcon &eyeIcon();
const PixelIcon &eyeShutIcon();
const PixelIcon &openSceneIcon();
const PixelIcon &addIcon();

// Pixels per icon pixel at the current display scale (1, 2, ...).
float iconPixel();
// Side of an icon on screen.
inline float iconSize() { return 16 * iconPixel(); }

// Draws `icon` with its top-left at `at` (rounded to whole pixels). `colour` 0: the
// icon's own; `alpha` dims it (a node inside an instance).
void drawPixelIcon(ImDrawList *draw, ImVec2 at, const PixelIcon &icon, ImU32 colour = 0, float alpha = 1.0f);
