// AssetInspector: the Inspector's view of a file selected in the FileSystem panel, as
// Godot's inspector shows a resource (docs/editor-plan.md, section 5.8):
//
//   - a preview: art at whole-pixel zoom, its animation playing (a choice of animation);
//     a map's layers; a font's sample text; a Play button for a sound effect (as the DS
//     plays it, asset_audio.h); a chip sound's editor (chip_sound_panel.h); a model turning
//     (model_preview.h); a material's fields (material_panel.h);
//   - what it costs the DS (asset_report.h): sizes, colours, VRAM, ROM, with warnings;
//   - what the converter said about it (errors in red);
//   - buttons to open it: a scene here, source in the code editor, anything in its program.
//
// It shows the editor's own conversion (ProjectAssets), the same the build makes; a file
// changed outside shows its new state after the assets reload.

#pragma once

#include "editor/panels/assets/chip_sound_panel.h"
#include "editor/panels/assets/material_panel.h"
#include "editor/project/game_folder/asset_report.h"
#include "editor/project/game_folder/project_files.h"
#include "editor/panels/assets/file_system_panel.h"

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

class AssetAudio;
class CanvasTextures;
class ModelPreview;
class ProjectAssets;

class AssetInspector
{
public:
    // `file`: the selected file; `absolutePath`: where it is on disk.
    std::optional<FileSystemAction> draw(const ProjectFileEntry &file, const std::string &absolutePath,
                                         const ProjectAssets &assets, CanvasTextures &textures, AssetAudio &audio,
                                         const InspectorChoices &choices, ImFont *bold);
    // Where a model is drawn turning (the app's; none: no preview).
    void setModelPreview(ModelPreview *preview) { modelPreview_ = preview; }
    // The files the inspector wrote since the last call (a chip sound's edits, a material's): the app's own
    // writes, which the project watcher mustn't take for outside changes (they would convert every asset).
    std::vector<std::string> takeWrittenFiles();
    // The material shown, if it was edited since the last call: for the preview, ahead of its file.
    std::optional<ConvertedMaterial> takeChangedMaterial() { return material_.takeChanged(); }
    // The last draw showed an animation (a sprite's frames by the clock): the editor keeps drawing.
    bool animating() const { return animating_; }

private:
    // A model: turning, then its cost (converted once per change of the file).
    void drawModel(const ProjectFileEntry &file, const std::string &absolutePath, CanvasTextures &textures);
    struct ModelFacts
    {
        std::filesystem::file_time_type written;
        AssetReport report;
        std::vector<std::string> messages;
    };
    std::map<std::string, ModelFacts> models_;
    ModelPreview *modelPreview_ = nullptr;

    // A scene file: what it asks of the DS at once (scene_budget.h), from the editor's loaded assets;
    // again when the file changes or is selected again (the assets may have reloaded).
    void drawScene(const ProjectFileEntry &file, const std::string &absolutePath, const ProjectAssets &assets,
                   bool selected);
    struct SceneFacts
    {
        std::filesystem::file_time_type written;
        AssetReport report;
        std::vector<std::string> messages;
    };
    std::optional<SceneFacts> scene_;

    void drawArt(const ProjectFileEntry &file, const ProjectAssets &assets, CanvasTextures &textures);
    void drawNinePatch(const BakedArt &art, const Texture &texture, CanvasTextures &textures);
    void drawMap(const ProjectFileEntry &file, const std::string &absolutePath, const ProjectAssets &assets,
                 CanvasTextures &textures);
    void drawFont(const ProjectFileEntry &file, CanvasTextures &textures);
    void drawEffect(const std::string &absolutePath, AssetAudio &audio);
    void drawReport(const AssetReport &report, const std::vector<std::string> &messages);

    // A sound read once per file (decoding takes a moment).
    struct Effect
    {
        Pcm source, converted;
        AssetReport report;
        std::string error;
    };
    std::map<std::string, Effect> effects_;
    ChipSoundPanel chipSound_;
    MaterialPanel material_;
    std::string animation_; // the animation playing ("" for all frames)
    bool animating_ = false;
    std::string shown_;     // the file shown last (a new one starts from its first animation)
    std::string playError_;
};
