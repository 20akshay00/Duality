// AssetInspector: the Inspector's view of a file selected in the FileSystem panel, as
// Godot's inspector shows a resource (docs/editor-plan.md, section 5.8):
//
//   - a preview: art at whole-pixel zoom, its animation playing (a choice of animation);
//     a map's layers; a font's sample text; a Play button for a sound effect (as the DS
//     plays it, asset_audio.h); a chip sound's editor (chip_sound_panel.h);
//   - what it costs the DS (asset_report.h): sizes, colours, VRAM, ROM, with warnings;
//   - what the converter said about it (errors in red);
//   - buttons to open it: a scene here, source in the code editor, anything in its program.
//
// It shows the editor's own conversion (ProjectAssets), the same the build makes; a file
// changed outside shows its new state after the assets reload.

#pragma once

#include "editor/panels/chip_sound_panel.h"
#include "editor/project/asset_report.h"
#include "editor/project/project_files.h"
#include "editor/panels/file_system_panel.h"

#include <map>
#include <optional>
#include <string>

class AssetAudio;
class CanvasTextures;
class ProjectAssets;

class AssetInspector
{
public:
    // `file`: the selected file; `absolutePath`: where it is on disk.
    std::optional<FileSystemAction> draw(const ProjectFileEntry &file, const std::string &absolutePath,
                                         const ProjectAssets &assets, CanvasTextures &textures, AssetAudio &audio);

private:
    void drawArt(const ProjectFileEntry &file, const ProjectAssets &assets, CanvasTextures &textures);
    void drawMap(const ProjectFileEntry &file, const ProjectAssets &assets, CanvasTextures &textures);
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
    std::string animation_; // the animation playing ("" for all frames)
    std::string shown_;     // the file shown last (a new one starts from its first animation)
    std::string playError_;
};
