// EditorIcons: the editor's pixel icons, read at start-up from editor/icons/
// (docs/editor-identity.html, section 5; editor/icons/README.md):
//
//   nodes/TYPE.png   a node type's icon, in its family's colours (what's drawn is the file)
//   ui/NAME.png      a UI icon as a mask: white is drawn in the caller's colour, grey darker
//   files/KIND.png   a kind of file in the FileSystem panel (folder, scene, art ...), as it is
//   app/logo.png     the logo (the window's icon, the menu bar)
//
// Every icon is 16x16 and is drawn at whole multiples of a pixel only (1x, 2x ...), like
// the games' sprites, so it stays sharp at any display scale. A type without an icon of
// its own uses its nearest base's (a game type its engine base's: Walker shows as a
// CharacterBody2D).

#pragma once

#include "imgui.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

class TypeCatalog;

struct EditorIcon
{
    uint32_t pixels[16 * 16] = {}; // RGBA, as ImGui's colours (IM_COL32)
};

class EditorIcons
{
public:
    // Reads every PNG in `folder`/nodes, /ui and /app. Problems (a file that isn't a
    // 16x16 PNG) go to `messages`.
    void load(const std::string &folder, std::vector<std::string> &messages);

    // A node type's icon ("instance: NAME" for an instance).
    const EditorIcon &node(const std::string &type, const TypeCatalog &catalog) const;
    // A UI icon by its file's name ("script"); an empty one if there's none.
    const EditorIcon &ui(const std::string &name) const;
    // A kind of file's icon ("art"); "file"'s if there's none.
    const EditorIcon &file(const std::string &name) const;
    const EditorIcon &logo() const { return logo_; }

private:
    std::map<std::string, EditorIcon> nodes_, ui_, files_;
    EditorIcon logo_, empty_;
};

// The editor's icons (loaded by the app at start-up).
EditorIcons &editorIcons();

// Pixels per icon pixel at the current display scale (1, 2, ...), and an icon's side.
float iconPixel();
inline float iconSize() { return 16 * iconPixel(); }

// Draws `icon` with its top-left at `at` (rounded to whole pixels). `tint` 0: the colours
// as they are; else multiplied by it (a UI mask drawn in the caller's colour). `alpha`
// dims it (a node inside an instance).
void drawIcon(ImDrawList *draw, ImVec2 at, const EditorIcon &icon, ImU32 tint = 0, float alpha = 1.0f);
