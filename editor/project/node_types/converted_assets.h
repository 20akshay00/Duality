// ConvertedAssets: what ProjectAssets converts from a game folder (fonts, art, maps, materials,
// models), as plain data with nothing registered with the engine yet. ProjectAssets::convert
// makes it on the asset loader's worker thread (asset_loader.h); ProjectAssets::adopt
// registers it on the user interface thread. AssetLoadProgress is what the worker reports while
// it converts, and how it is told to stop.

#pragma once

#include "duality/asset_pipeline/fonts/font_converter.h"
#include "duality/asset_pipeline/art/art_converter.h"
#include "duality/asset_pipeline/maps/runtime_maps.h"
#include "duality/asset_pipeline/models/material_converter.h"
#include "duality/asset_pipeline/models/model_converter.h"

#include <atomic>
#include <mutex>
#include <string>
#include <vector>

struct ConvertedAssets
{
    std::vector<BakedFont> fonts; // the engine's fonts/, then the game's
    std::vector<BakedArt> art;
    std::vector<std::string> artMessages; // the art converter's errors and warnings, with their paths
    RuntimeMaps::Converted maps;
    std::vector<ConvertedMaterial> materials;
    std::vector<ConvertedModel> models;
    std::vector<std::string> soundNames;
    std::vector<std::string> messages; // every problem, for the Output panel
};

class AssetLoadProgress
{
public:
    struct Snapshot
    {
        std::string file; // the file being converted ("models/tower.glb"), or empty between files
        int done = 0;     // files converted so far
        int total = 0;    // files in all (0 while they are being listed)
    };
    void set(const std::string &file, int done, int total) // the worker
    {
        std::lock_guard<std::mutex> lock(mutex_);
        snapshot_ = {file, done, total};
    }
    Snapshot snapshot() const // any thread
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return snapshot_;
    }
    // The worker checks this between files and returns early when set.
    bool cancelled() const { return cancelled_.load(); }
    void cancel() { cancelled_.store(true); }

private:
    mutable std::mutex mutex_;
    Snapshot snapshot_;
    std::atomic<bool> cancelled_{false};
};
