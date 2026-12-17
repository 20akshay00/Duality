// AssetReport: what an asset costs the DS, as the inspector shows a file selected in the
// FileSystem panel (docs/editor-plan.md, section 5.8): a few facts, and warnings where the
// art or sound is shaped badly for the hardware. Computed from what the converters make
// (the same the build makes), so the numbers are the game's.
//
//   sprites      the hardware size, 4bpp or 8bpp and why, frames and animations, VRAM (all
//                frames are in VRAM while a sprite uses it) of the 128 KB per screen
//   backgrounds  distinct tiles of the 1024 per screen, their VRAM
//   effects      length, the rate it's converted to, its size in the ROM
//   music        a tracker module, its size
//   models       one draw's polygons and vertices of the DS's 2048 / 6144 a frame, meshes and
//                surfaces, the commands' size in the ROM, texture memory and palettes, collision density
//   scenes       the most polygons and vertices drawn at once, 3D texture memory per slot (scene_budget.h)
//
// Plain C++ (no SDL, no ImGui), tested in tests/editor/project/.

#pragma once

#include "duality/asset_pipeline/art/art_converter.h"
#include "duality/asset_pipeline/models/model_converter.h"
#include "duality/asset_pipeline/scenes/scene_budget.h"
#include "duality/asset_pipeline/sound/sound_converter.h"

#include <cstdint>
#include <string>
#include <vector>

struct AssetFact
{
    std::string label; // "VRAM"
    std::string value; // "2 KB (4 frames of 512 B), 1.6 % of a screen's 128 KB"
};

struct AssetReport
{
    std::vector<AssetFact> facts;
    std::vector<std::string> warnings; // shaped badly for the DS, but it works
};

// "512 B", "2 KB", "18.7 KB", "1.2 MB".
std::string byteSize(uint64_t bytes);

AssetReport artReport(const BakedArt &art);
// An effect: `source` as read, `converted` as the build makes it (resample()).
AssetReport effectReport(const Pcm &source, const Pcm &converted);
// A recording streamed as music (sound_import_settings.h: longer than 10 s, or "stream":
// true): as the build encodes it (at most 32768 Hz, IMA-ADPCM), in the ROM's files.
AssetReport streamReport(double seconds, int sourceRate, int rate, int channels);
// A tracker module: its file's size.
AssetReport musicReport(uint64_t fileBytes);
// A glTF model, converted with its meshes and textures (model_converter.h).
AssetReport modelReport(const ConvertedModel &model);
// A scene file's budget (scene_budget.h): its polygons, vertices and 3D textures at once. Its errors
// (textures that don't fit) are the caller's to show. Empty for a scene with nothing 3D.
AssetReport sceneReport(const SceneBudget &budget);
