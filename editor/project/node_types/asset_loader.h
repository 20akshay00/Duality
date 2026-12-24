// AssetLoader: converts a game's assets on a worker thread, so a game that takes tens of seconds
// to convert (3D textures without the build's cache) opens with the editor still usable. The work
// (ProjectAssets::convert) makes plain data and registers nothing with the engine; poll() hands
// the result to the user interface thread, which registers it (ProjectAssets::adopt) after
// unloading the preview.
//
// One worker at a time. start() during a load cancels it and queues the new request, which
// starts once the old worker has ended (at its next file), so two never share the converters'
// settings. cancel() drops both; nothing is handed over. The destructor (or stop()) cancels
// and waits for the worker.
//
//     AssetLoader loader(work, beforeWork);
//     loader.start({projectFolder, engineFolder});
//     // each frame:
//     if (std::optional<ConvertedAssets> c = loader.poll())
//         assets.adopt(std::move(*c), messages);

#pragma once

#include "editor/project/node_types/converted_assets.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>

struct AssetLoadRequest
{
    std::string projectFolder, engineFolder;
};

class AssetLoader
{
public:
    // Runs on the worker: may touch no engine globals, ImGui or SDL.
    using Work = std::function<ConvertedAssets(const AssetLoadRequest &, AssetLoadProgress &)>;
    // Runs on the calling thread just before a worker starts (the converters' settings).
    using BeforeWork = std::function<void(const AssetLoadRequest &)>;

    explicit AssetLoader(Work work, BeforeWork beforeWork = {});
    ~AssetLoader() { stop(); }
    AssetLoader(const AssetLoader &) = delete;
    AssetLoader &operator=(const AssetLoader &) = delete;

    void start(const AssetLoadRequest &request);
    void cancel();
    void stop(); // cancel, then wait for the worker to end
    // The finished load's result, once; nullopt while converting, after a cancel, or when a newer
    // request has replaced it (that one starts here).
    std::optional<ConvertedAssets> poll();
    bool busy() const { return running_ || queued_.has_value(); } // converting, or about to
    AssetLoadProgress::Snapshot progress() const;

private:
    void launch(const AssetLoadRequest &request);
    void join();

    Work work_;
    BeforeWork beforeWork_;
    std::thread worker_;
    bool running_ = false;                       // a worker started and not yet joined
    std::shared_ptr<AssetLoadProgress> progress_; // the running worker's
    std::atomic<bool> finished_{false};          // set by the worker after it fills result_
    std::optional<ConvertedAssets> result_;
    std::optional<AssetLoadRequest> queued_;
};
