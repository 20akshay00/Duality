// AnimationPanel: the keyframe animations of an AnimationPlayer, on a timeline (site/internals/
// gameplay-helpers.md, "Keyframe animations"; the file format: keyframe_converter.h). A tab in the bottom dock.
//
// It shows the AnimationPlayer selected last, and keeps it while other nodes are selected (so the
// Inspector's key buttons can key them); pinned, it also ignores other players. Its file is an
// AnimationFile (editor/document/animation_file/), with its own undo: Undo and Redo go to it while the
// panel has the focus. Save saves it with the scene.
//
// Scrubbing and playing write the animation's values onto the preview tree only (keyframe_preview.h);
// the scene file never changes. Stop rebuilds the preview, as the scene is. Every change to the file
// replaces its library in RuntimeKeyframes, so the preview (and the Inspector's Play) see it unsaved.

#pragma once

#include "editor/document/animation_file/animation_file.h"
#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/scene_queries/instance_paths.h"
#include "editor/output_log/output_log.h"
#include "editor/widgets/property_fields/property_editor.h"
#include "editor/project/node_types/type_catalog.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

class PreviewScene;
class RuntimeKeyframes;

// What the panel works with this frame.
struct AnimationPanelContext
{
    SceneDocument *doc; // the active scene, or nullptr
    const TypeCatalog &catalog;
    const InspectorChoices &choices;
    const SceneTextSource &sources;
    RuntimeKeyframes &keyframes;
    std::string projectFolder; // "" while no game is open
    OutputLog &log;
};

class AnimationPanel
{
public:
    static constexpr const char *WINDOW_ID = "Animation";

    void draw(const AnimationPanelContext &context);
    // After the preview tree is synced: the animation at the playhead written onto it, while previewing.
    // `shown`: the scene the preview holds.
    void applyPreview(const SceneDocument *shown, PreviewScene &preview, const RuntimeKeyframes &keyframes);
    // Whether the preview tree should be rebuilt as the scene is (previewing stopped); asks once.
    bool takePreviewReset();
    // Whether a library in RuntimeKeyframes was replaced this frame (a player playing it must stop).
    bool takeLibraryChanged();

    // The Inspector's key buttons: whether an animation is open to key into, and a key for the node at
    // `nodePath` (from the scene's root) at the playhead. False, with the reason in the log, if not.
    bool keying(const SceneDocument *doc) const;
    bool keyProperty(const std::string &nodePath, const std::string &type, const std::string &property,
                     const OrderedJson &value, OutputLog &log);

    // Undo and Redo while the panel has the focus.
    bool hasFocus() const { return focused_; }
    bool canUndo() const;
    bool canRedo() const;
    void undo();
    void redo();
    // Writes every animation file with unsaved changes; false if one failed (the log says why).
    bool saveAll(OutputLog &log);
    bool anyDirty() const;
    void projectClosed(); // forgets the files and the player

private:
    AnimationFile *file(); // the player's, if loaded
    const AnimationFile *file() const;
    void followSelection(const AnimationPanelContext &c);
    void drawNoFile(const AnimationPanelContext &c, const std::string &library);
    void drawTopBar(const AnimationPanelContext &c, AnimationFile &f);
    void drawKeyStrip(const AnimationPanelContext &c, AnimationFile &f);
    void drawTimeline(const AnimationPanelContext &c, AnimationFile &f);
    void drawAddTrack(const AnimationPanelContext &c, AnimationFile &f);
    void keyMenu(AnimationFile &f);
    void syncRuntime(const AnimationPanelContext &c); // the open file's library, again, if it changed
    std::string playerBase() const; // the player's parent's path from the root; tracks start there
    void select(int animation);
    void setPlayhead(double frame);
    void stopPreview();

    // The player: its scene and path from the root ("" none).
    const SceneDocument *doc_ = nullptr;
    bool hasPlayer_ = false;
    std::string playerPath_, library_; // playerPath_ "": the root
    bool pinned_ = false;
    bool showTab_ = false; // a player was newly selected: bring the tab to the front
    bool focused_ = false;

    std::map<std::string, AnimationFile> files_; // by library, loaded once, kept while the game is open
    std::map<std::string, std::string> fileErrors_; // a library whose file can't be read: why
    std::map<std::string, uint64_t> runtimeRevision_; // the file revision RuntimeKeyframes holds
    std::map<std::string, std::vector<std::string>> convertErrors_; // as RuntimeKeyframes said, by library
    bool libraryChanged_ = false;

    int animation_ = 0;
    double playhead_ = 0; // frames
    bool playing_ = false;
    bool previewing_ = false, resetPreview_ = false;
    std::vector<bool> applied_; // per track, from the last applyPreview: whether it fit the scene

    std::vector<AnimationKeyRef> selection_;
    // A key drag: from where the mouse went down, the frames moved so far (applied on release).
    bool draggingKeys_ = false, scrubbing_ = false;
    float dragStartX_ = 0;
    int dragFrames_ = 0;
    std::optional<AnimationKeyRef> menuKey_; // the key right-clicked (its menu)
    int menuTrack_ = -1, menuFrame_ = 0;     // the row and frame right-clicked on empty space

    float pixelsPerFrame_ = 4;
    double scroll_ = 0; // the first frame shown
    bool fit_ = true;   // the next timeline drawn fits the whole animation
    double lengthField_ = 1; // seconds, while the field isn't being edited
    std::string nameField_, newLibrary_;
    int addTrackNode_ = -1;
    PropertyEditor valueEditor_;
};
