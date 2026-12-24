#include "editor/project/node_types/asset_loader.h"

#include <exception>

AssetLoader::AssetLoader(Work work, BeforeWork beforeWork) : work_(std::move(work)), beforeWork_(std::move(beforeWork))
{
}

void AssetLoader::launch(const AssetLoadRequest &request)
{
    if (beforeWork_)
        beforeWork_(request);
    progress_ = std::make_shared<AssetLoadProgress>();
    finished_.store(false);
    result_.reset();
    running_ = true;
    worker_ = std::thread([this, request, progress = progress_] {
        try
        {
            result_ = work_(request, *progress);
        }
        catch (const std::exception &e)
        {
            ConvertedAssets failed;
            failed.messages.push_back(std::string("converting the assets failed: ") + e.what());
            result_ = std::move(failed);
        }
        finished_.store(true); // after result_: poll() reads it once it sees this
    });
}

void AssetLoader::join()
{
    if (worker_.joinable())
        worker_.join();
    running_ = false;
}

void AssetLoader::start(const AssetLoadRequest &request)
{
    if (running_)
    {
        progress_->cancel();
        queued_ = request;
        return;
    }
    launch(request);
}

void AssetLoader::cancel()
{
    queued_.reset();
    if (running_)
        progress_->cancel();
}

void AssetLoader::stop()
{
    cancel();
    join();
    result_.reset();
}

std::optional<ConvertedAssets> AssetLoader::poll()
{
    std::optional<ConvertedAssets> out;
    if (running_ && finished_.load())
    {
        join();
        if (!progress_->cancelled())
            out = std::move(result_);
        result_.reset();
    }
    if (!running_ && queued_)
    {
        const AssetLoadRequest request = *queued_;
        queued_.reset();
        out.reset(); // a newer request replaces a result not yet handed over
        launch(request);
    }
    return out;
}

AssetLoadProgress::Snapshot AssetLoader::progress() const
{
    return progress_ ? progress_->snapshot() : AssetLoadProgress::Snapshot{};
}
