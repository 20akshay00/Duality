#include "editor/widgets/toolbar_help.h"

namespace {

// In the order the Docs page lists them: the bar's controls left to right.
constexpr ToolbarHelpEntry ENTRIES[] = {
    {"view.world", "Canvas", "World", "Tab",
     "The whole scene, as one world. Tab switches between World and Screens."},
    {"view.screens", "Canvas", "Screens", "Tab",
     "Both DS screens, as the DS shows them. Tab switches between Screens and World."},
    {"view.3d", "Canvas", "3D", "",
     "The 3D nodes from the editor's camera, as the DS draws them. Middle drag orbits; Shift + middle "
     "drag, or Space + drag, pans. The wheel zooms. Right drag with W A S D Q E flies. F frames; Home resets "
     "the camera. Numpad 1, 3 and 7 look from the front, the right and the top (with Ctrl: from the other "
     "side); numpad 5 switches to an orthogonal view."},
    {"view.source", "Canvas", "Source", "", "The scene file, as Save writes it. It can't be edited here."},
    {"tool.select", "Canvas", "Select", "Q",
     "Click to select, drag to move. Shift+click adds or removes a node; a drag on empty space draws a box "
     "around what to select. Alt+click picks the next thing under the cursor, the one covered."},
    {"tool.move", "Canvas", "Move", "W",
     "Drag the arrows to move. In 3D an arrow moves along its axis and a square across its plane."},
    {"tool.rotate", "Canvas", "Rotate", "E",
     "Drag the ring to turn. Shift turns in 15 degree steps. In 3D a ring turns about its axis, and the outer "
     "one about the line of sight."},
    {"tool.scale", "Canvas", "Scale", "R",
     "Drag the squares to scale. In 3D a box scales along its axis, and the centre scales all three."},
    {"flag.lock", "Canvas", "Lock", "Ctrl+L",
     "The canvas can't select or move it, nor what's under it. Lit when every selected node is locked."},
    {"flag.group", "Canvas", "Group", "Ctrl+G",
     "A click on its children in the canvas selects it. Lit when every selected node is grouped."},
    {"scene", "Canvas", "Scene", "",
     "This scene's layout and screen plan; click to change. Both screens: one world over the two, the bottom "
     "screen at y 256. One screen: its own world from (0, 0), while the other screen's scene runs on. The "
     "screen plan is the project's (changed in Project settings) or one of the scene's own. In 3D the layout "
     "picks the screen the 3D picture goes to."},
    {"snap.2d", "Canvas", "Snap", "",
     "Moves go to the grid; Ctrl while dragging does the opposite. Positions are always whole pixels."},
    {"snap.grid", "Canvas", "Grid size", "", "The grid's size in pixels. 8 is a DS tile."},
    {"snap.local", "Canvas", "Local", "T",
     "Move and rotate along the node's own axes. Off: along the world's. Scale always uses the node's own."},
    {"snap.3d", "Canvas", "Snap", "",
     "Moves, turns and scales go in steps. Ctrl while dragging does the opposite. A model dropped on the "
     "view lands on the grid."},
    {"snap.steps", "Canvas", "Snapping steps", "",
     "The steps of a move, a turn and a scale; click to change. The popup's last button sets Godot's: "
     "1 m, 15 degrees, 10 %."},
    {"beside", "Canvas", "Beside", "",
     "A one-screen scene shown dimmed on the other screen. It shows, in the Screens view, what the player "
     "sees beside this one. For reference only: it isn't saved in the scene."},
    {"play.target", "Play", "Play target", "",
     "Where Play runs the game. An emulator: the game starts in it. DSi (Wi-Fi): a debug "
     "build, sent to a DSi running dlrun (docs/learning/remote-run.html)."},
};

} // namespace

std::span<const ToolbarHelpEntry> toolbarHelpEntries() { return ENTRIES; }

const ToolbarHelpEntry *findToolbarHelp(std::string_view id)
{
    for (const ToolbarHelpEntry &e : ENTRIES)
        if (id == e.id)
            return &e;
    return nullptr;
}

std::string_view firstSentence(std::string_view text)
{
    const size_t end = text.find(". ");
    return end == std::string_view::npos ? text : text.substr(0, end + 1);
}

std::string toolbarTipTitle(const ToolbarHelpEntry &e)
{
    std::string title = e.name;
    if (*e.shortcut)
        title += std::string(" (") + e.shortcut + ")";
    return title;
}

bool hasMoreHelp(const ToolbarHelpEntry &e) { return firstSentence(e.text).size() < std::string_view(e.text).size(); }
