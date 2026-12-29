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
     "around what to select. In 2D, Alt+click picks the next thing under the cursor, the one covered. In 3D "
     "the box takes what shows in it."},
    {"tool.move", "Canvas", "Move", "W",
     "Drag the arrows to move. In 3D an arrow moves along its axis and a square across its plane; "
     "the arrow keys nudge along the ground by 0.1 m (Shift: the snap step), Page Up and Page Down up and down."},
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
    {"language", "Canvas", "Language", "",
     "The language the canvas shows. A Label whose text is a key of strings.csv shows that key's text in "
     "this language, unsaved edits in the Strings panel included. For the preview only: the game starts "
     "in the console's language."},
    {"play.target", "Play", "Play target", "",
     "Where Play runs the game. An emulator: the game starts in it. DSi (Wi-Fi): a debug "
     "build, sent to a DSi running dlreceive (site/guides/dsi.md, Testing on a DSi). On the PC host, Restart on save "
     "rebuilds the running game when a script is saved and restarts it in the same scene."},
    {"animation.pin", "Animation", "Pin", "",
     "Keeps this player when another AnimationPlayer is selected. Unpinned, the panel shows the player "
     "selected last, and keeps it while other nodes are selected."},
    {"animation.choose", "Animation", "Animation", "",
     "The animation shown, from the player's file. The file is animations/LIBRARY.anim.json; code "
     "plays an animation as player->play(\"NAME\")."},
    {"animation.new", "Animation", "New", "", "Adds an animation to the file, a second long, with no tracks."},
    {"animation.rename", "Animation", "Rename", "",
     "Renames the animation. Scripts and autoplay that name it must be changed by hand."},
    {"animation.delete", "Animation", "Delete", "", "Removes the animation from the file. Undo brings it back."},
    {"animation.length", "Animation", "Length", "",
     "How long it lasts, in seconds. It is rounded to whole frames (60 a second); keys past a new end are "
     "removed."},
    {"animation.loop", "Animation", "Loop", "",
     "Goes round from the end to the start. Without it, the last frame holds and animationFinished is "
     "emitted."},
    {"animation.start", "Animation", "To the start", "", "Moves the playhead to 0 and shows that moment."},
    {"animation.play", "Animation", "Play", "",
     "Plays it in the canvas from the playhead. Method keys aren't called in the editor."},
    {"animation.stop", "Animation", "Stop", "",
     "Stops previewing: the canvas shows the scene as it is again. The scene file never changes."},
    {"animation.addTrack", "Animation", "+ Track", "",
     "Animates a property of a node, or calls a method. Pick the node, then the member; the first key "
     "goes at the playhead."},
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
