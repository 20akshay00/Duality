// InspectorPanel: the selected node's properties (docs/editor-plan.md, section 5.5),
// driven by the TypeCatalog (registry.json and docs.json).
//
// Properties are grouped by the class that declares them, base first (Node2D's, then
// Sprite2D's, then the game type's, marked #), as in Godot; a doc's @group folds some
// under a heading. Each shows its value: what this file sets (in bold, with a button
// to remove it), else what the instanced scene sets (in cyan), else the type's default.
// Hovering a name shows its doc, type and default.
//
// A node inside an instance (selected on the canvas) is edited the same way; its values
// are written as overrides on the instance node. Fields: property_editor.h. Every change
// is a SetPropertiesCommand, so it is undoable. A node's groups are in their own tab
// (groups_panel.h).

#pragma once

#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/scene_queries/instance_paths.h"
#include "editor/output_log/output_log.h"
#include "editor/widgets/property_fields/property_editor.h"
#include "editor/project/node_types/type_catalog.h"

#include "imgui.h"

#include <optional>
#include <string>

class AnimationPreview;
class ParticlesPreview;
class SoundPreview;
struct NodeValues;

class InspectorPanel
{
public:
    void draw(SceneDocument *doc, const TypeCatalog &catalog, const InspectorChoices &choices,
              const SceneTextSource &sources, ImFont *bold);

    bool openScript = false; // set when its "Open script" button is clicked (the app runs the command)
    std::vector<std::string> warnings; // the selected node's configuration warnings, shown under its header
    bool updating = false; // the game's types are being rebuilt (registry_refresh.h): said at the top
    std::string engineProgress; // "120/278" while that build compiles the engine, else ""
    AnimationPreview *animationPreview = nullptr; // an AnimationPlayer's Play buttons play in the canvas
    ParticlesPreview *particlesPreview = nullptr; // a Particles2D's Play button plays it in the canvas
    SoundPreview *soundPreview = nullptr; // an AudioStreamPlayer's Play button plays its sound
    std::string soundsFolder;             // the game's sounds/
    // The Animation panel has an animation open: each property a track can animate gets a key button,
    // which asks for a key at the panel's playhead (the app hands it on, then clears it).
    bool keying = false;
    struct KeyRequest
    {
        std::string nodePath, type, property; // nodePath from the root; type: the engine type declaring it
        OrderedJson value;                    // as the Inspector shows it
    };
    std::optional<KeyRequest> keyRequest;

private:
    // An AnimationPlayer's model's animations, each with Play / Stop (animation_preview.h).
    void animationSection(const std::string &playerPath, const std::string &library);
    // A Particles2D's Play / Stop (particles_preview.h).
    void particlesSection(const std::string &path);
    // An AudioStreamPlayer's Play / Stop (sound_preview.h).
    void soundSection(const NodeValues &values, const TypeCatalog &catalog);
    void row(SceneDocument &doc, const CatalogMember &m, const OrderedJson &own, const OrderedJson &inherited,
             const std::string &instanceOf, const TypeCatalog &catalog, const InspectorChoices &choices, ImFont *bold);
    void commit(SceneDocument &doc, const std::string &property, const OrderedJson &value);

    PropertyEditor editor_;
    std::string nodePath_, nodeType_; // this frame's node, for the key buttons
    const TypeCatalog *catalog_ = nullptr; // this frame's, for commit()
    SceneTextSource sources_;
};
