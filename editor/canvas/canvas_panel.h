// CanvasPanel: the scene tab's contents (docs/editor-plan.md, section 5.6): the open
// scene drawn and edited.
//
//   World view (default)  the whole scene, drawn by the editor from the preview tree
//                         (canvas_items.h): pan with the middle mouse or Space + drag,
//                         zoom with the wheel toward the cursor; the two DS screens'
//                         views drawn as frames (pink: top, cyan: bottom)
//   Screens view (Tab)    exactly what the DS shows, both screens and the gap, through
//                         the engine's renderer and the display emulator; click to select
//   3D                    the scene's 3D nodes from the editor's own camera (viewport_3d.h); its
//                         Camera toggle shows the scene's Camera3D's picture as the DS draws it.
//                         A scene with 3D nodes opens here; Tab goes to Screens and back
//   Text                  the text Save writes (read only)
//
// Tools (transform_tool.h): Q select, W move, E rotate, R scale; arrows nudge by a pixel
// (Shift: by the grid), in 3D by 0.1 m along the ground (Shift: by the snap step) and Page Up and Page
// Down up and down; F frames the selection; Esc cancels a drag. Snapping to the grid
// (8 px, a DS tile) is on by default; Ctrl while dragging turns it off or on. In the 3D view the
// same tools give the selection 3D handles (transform_gizmo_3d.h); T switches move and rotate
// between the world's axes and the node's own; snapping steps are 1 m, 15 degrees and 10 %.
//
// A click selects what is under the cursor, or the instance it belongs to (a coin, not
// the coin's sprite); a body with only a shape is selected by clicking inside it. Changes
// go to the document as SetPropertiesCommands: a node inside an instance gets an override
// on the instance node.
//
// Gizmos (gizmos/gizmo_set.h) draw what nodes have beyond an image (collision shapes, rays,
// camera limits) and give the selected node handles, which come before the transform
// tool's: drag one to edit; Ctrl+click adds a polygon point, a right-click on one removes
// it. What can't be done (a ninth point) is said in the status line.
//
// The toolbar's layout menu sets the scene's layout (SetSceneSettingsCommand): both screens,
// or one (the top or the bottom), whose world is its own (nodes/tree/scene_stage.h). A
// one-screen scene shows one frame in the world view; in the screens view another one-screen
// scene can be shown alongside it, dimmed on the other screen, for reference (the app keeps
// the choice per scene, editor-only).

#pragma once

#include "duality/asset_pipeline/project/screen_plan_file.h"
#include "editor/canvas/preview/screens_picture.h"
#include "editor/canvas/view_2d/canvas_items.h"
#include "editor/canvas/view_2d/canvas_view.h"
#include "editor/canvas/view_2d/gizmos/gizmo_set.h"
#include "editor/canvas/view_2d/transform_tool.h"
#include "editor/canvas/view_3d/viewport_3d.h"

#include "imgui.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

class CanvasTextures;
class PreviewScene;
class SceneDocument;

enum class CanvasMode
{
    World,
    Screens,
    ThreeD, // the 3D view (viewport_3d.h)
    Text,
};

// The scene shown alongside a one-screen scene in the screens view.
struct CanvasAlongside
{
    std::vector<std::string> choices;      // one-screen scenes that could go on the other screen
    std::string chosen;                    // "" for none
    const PreviewScene *preview = nullptr; // the chosen one, loaded on the other engine
};

class CanvasPanel
{
public:
    // Inside the scene's tab window. `preview` holds this document's scene; `problems`:
    // what went wrong building it. `projectPlan`: the project's screen plan, shown in the Scene
    // menu for a scene without its own.
    void draw(SceneDocument &doc, PreviewScene &preview, CanvasTextures &textures,
              const std::vector<std::string> &problems, ImFont *mono, const CanvasAlongside &alongside,
              const ScreenPlanSpec &projectPlan);
    // Another scene chosen in the toolbar to go alongside ("" for none), once.
    std::optional<std::string> takeAlongsideChoice() { return std::exchange(alongsideChoice_, std::nullopt); }
    // The game's languages (strings.csv's codes; none: no picker) and the one the preview shows,
    // for the toolbar's language picker. Set before draw().
    void setLanguages(std::vector<std::string> codes, std::string shown)
    {
        languages_ = std::move(codes);
        language_ = std::move(shown);
    }
    // A language chosen in the toolbar, once.
    std::optional<std::string> takeLanguageChoice() { return std::exchange(languageChoice_, std::nullopt); }
    void forget(const SceneDocument &doc) { views_.erase(&doc); }

    bool dragging() const { return tool_.dragging() || gizmos_.dragging() || view3D_.dragging(); }
    void cancelDrag(PreviewScene &preview);

private:
    struct DocumentView
    {
        CanvasView view;
        CanvasMode mode = CanvasMode::World;
        // The Screens view: a whole scale (0: the largest that fits) and an offset in pixels
        // (the wheel zooms by whole steps, toward the mouse; the middle button pans; F fits).
        int screensScale = 0;
        CanvasPoint screensPan{0, 0};
        // The 3D view: the editor's camera (framed on the scene the first time), or the scene's own.
        OrbitCamera orbit;
        bool orbitFramed = false;
        bool throughCamera = false;
        bool modeChosen = false; // a scene with 3D nodes opens in the 3D view
        // The view the tab strip showed last frame. ImGui's tab bar selects a tab a frame after
        // it is asked to, so a mode set elsewhere (Tab, the 3D default) is asked for until shown.
        CanvasMode tabShown = CanvasMode::World;
    };
    Viewport3D view3D_;
    ScreensPicture screens_; // the Screens view's and Through Camera3D's DS frame

    // The views as a tab strip; under it, the bar of what the view uses (nothing in Source).
    void drawViewTabs(DocumentView &dv);
    void drawToolbar(DocumentView &dv, SceneDocument &doc, const CanvasAlongside &alongside,
                     const ScreenPlanSpec &projectPlan);
    // The Scene button: the layout and the screen plan in effect, both chosen in its popup.
    void drawSceneMenu(SceneDocument &doc, const ScreenPlanSpec &projectPlan);
    ScreenPlanSpec planDraft_; // the scene's own plan's fields while the popup is open
    static std::string sceneMenuLabel(const SceneDocument &doc);
    // With a one-screen scene in the Screens view: the scene shown on the other screen.
    void drawBeside(SceneDocument &doc, const CanvasAlongside &alongside);
    void drawWorld(DocumentView &dv, SceneDocument &doc, PreviewScene &preview, CanvasTextures &textures,
                   CanvasPoint origin, CanvasPoint size);
    void drawScreens(DocumentView &dv, SceneDocument &doc, PreviewScene &preview, CanvasTextures &textures,
                     CanvasPoint origin, CanvasPoint size, const CanvasAlongside &alongside);
    void handleKeys(DocumentView &dv, SceneDocument &doc, PreviewScene &preview, CanvasPoint size);
    // A texture, scene or map dragged from the FileSystem panel and dropped on the world view:
    // a Sprite2D or an instance where it was dropped, under the selected node.
    void dropAsset(DocumentView &dv, SceneDocument &doc, PreviewScene &preview, CanvasPoint origin);
    // A model or scene dropped on the 3D view: an instance where it lands (Viewport3D::dropPoint),
    // under the selected 3D node (else the root), in its space.
    void dropAsset3D(DocumentView &dv, SceneDocument &doc, PreviewScene &preview, CanvasPoint origin, CanvasPoint size);
    // The 3D view's part of the toolbar's right end: local axes, snapping and its steps.
    void drawSnap3D();
    // Rulers along the top and left edges, in world pixels, with the cursor marked.
    void drawRulers(const CanvasView &view, CanvasPoint origin, CanvasPoint size);
    void drawStatus(const DocumentView &dv, const std::vector<std::string> &problems, CanvasPoint origin,
                    CanvasPoint size);

    // What a click on `node` selects: it, or the instance it is inside (unless that one's
    // children are editable); then into the document.
    void selectFromCanvas(SceneDocument &doc, PreviewScene &preview, Node *node);
    static std::string clickTarget(const SceneDocument &doc, const PreviewScene &preview, const Node &node); // its path
    // Whether a click on `node` would select a locked node (canvas_flags: it, or under one): then it isn't picked.
    static bool lockedOnCanvas(const SceneDocument &doc, const PreviewScene &preview, const Node &node);
    void commitDrag(SceneDocument &doc);
    void commitGizmoDrag(SceneDocument &doc);
    void applyGizmoEdit(SceneDocument &doc, const GizmoEdit &edit);
    void notify(const std::string &text); // a message in the status line, for a few seconds
    void frameSelection(DocumentView &dv, SceneDocument &doc, PreviewScene &preview, CanvasPoint size);

    std::map<const SceneDocument *, DocumentView> views_;
    std::optional<std::string> alongsideChoice_;
    std::vector<std::string> languages_;
    std::string language_;
    std::optional<std::string> languageChoice_;
    void drawLanguage();
    TransformTool tool_;
    GizmoSet gizmos_;
    std::string notice_;
    double noticeUntil_ = 0;
    CanvasItems items_;
    bool snap_ = true;
    int grid_ = 8;
    // The 3D view: move and rotate along the node's own axes (T), and the snapping steps (Godot's).
    bool localAxes_ = false;
    Snap3D snap3D_;
    bool panning_ = false;
    int dragOwner_ = -1;     // the document node the drag writes to
    std::string dragInner_;  // and the path inside it (an instance's insides)
    CanvasPoint dragFrom_;   // where the mouse went down (screen)
    bool dragMoved_ = false; // has it gone far enough to be a drag?
    bool hasCursor_ = false; // the cursor's world position, for the status line
    CanvasPoint cursor_;

    // Several selected: the others a move takes along (the main one is the tool's).
    struct Follower
    {
        int node;                 // the document's
        Node2D *n2;               // the preview's
        Vector2 startPosition;    // its own, in its parent's space
        CanvasPoint startGlobal;  // in the world
        CanvasTransform parent;   // its parent's, to go back from the world
    };
    std::vector<Follower> followers_;
    CanvasTransform mainParent_;
    Vector2 mainStart_;
    // The other selected nodes an edit of the main one takes along: the outermost, without the locked
    // ones. None when the main one is inside an instance or another selected node (which moves it).
    static std::vector<int> nodesAlongWithMain(const SceneDocument &doc);
    void startFollowers(SceneDocument &doc, PreviewScene &preview);
    void nudge3D(SceneDocument &doc, PreviewScene &preview, const OrbitCamera &camera, const Node3D &main);
    void moveFollowers();
    // The file's own node a click on `node` is (-1: one inside an instance).
    int ownNodeAt(const SceneDocument &doc, const PreviewScene &preview, const Node &node);

    // A box dragged out on empty space selects what it touches (Shift: adds to the selection).
    bool boxing_ = false;
    bool boxAdds_ = false;
    CanvasPoint boxFrom_; // world
    void finishBox(SceneDocument &doc, const PreviewScene &preview, CanvasPoint to);
    // Selects what a box touched (`adds`: besides what is selected), without the locked nodes and the root.
    void selectBoxed(SceneDocument &doc, const PreviewScene &preview, const std::vector<Node *> &nodes, bool adds);
};
