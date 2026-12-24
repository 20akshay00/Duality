// Tests for AssetLoader (editor/project/node_types/asset_loader.h): the worker's result handed over
// once, a reload during a load, a cancel, and a stop while the worker is busy.

#include "editor/project/node_types/asset_loader.h"
#include "tests/check.h"

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

namespace {

// Work that waits until released (or cancelled), and says which request it served.
struct FakeWork
{
    std::atomic<int> started{0}, release{0};
    std::vector<std::string> before; // beforeWork's requests, on the test's thread

    AssetLoader loader()
    {
        return AssetLoader(
            [this](const AssetLoadRequest &r, AssetLoadProgress &progress) {
                const int n = ++started;
                progress.set(r.projectFolder + "/file", 0, 2);
                while (release.load() < n && !progress.cancelled())
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                ConvertedAssets c;
                c.soundNames.push_back(r.projectFolder);
                return c;
            },
            [this](const AssetLoadRequest &r) { before.push_back(r.projectFolder); });
    }
};

// Polls until a result comes or the loader is idle (at most about 2 s).
std::optional<ConvertedAssets> waitFor(AssetLoader &loader)
{
    for (int i = 0; i < 2000; i++)
    {
        if (std::optional<ConvertedAssets> c = loader.poll())
            return c;
        if (!loader.busy())
            return std::nullopt;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return std::nullopt;
}

void waitStarted(FakeWork &work, int n)
{
    for (int i = 0; i < 2000 && work.started.load() < n; i++)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

} // namespace

TEST(asset_loader_hands_the_result_over_once)
{
    FakeWork work;
    AssetLoader loader = work.loader();
    CHECK(!loader.busy());
    loader.start({"game", "engine"});
    CHECK(loader.busy());
    waitStarted(work, 1);
    CHECK(loader.progress().file == "game/file" && loader.progress().total == 2);
    CHECK(!loader.poll()); // still converting
    work.release = 1;
    std::optional<ConvertedAssets> c = waitFor(loader);
    CHECK(c && c->soundNames == std::vector<std::string>{"game"});
    CHECK(!loader.busy());
    CHECK(!loader.poll());
    CHECK(work.before == std::vector<std::string>{"game"});
}

// A reload during a load: the first is cancelled, the second starts after it ended (never two
// workers at once), and only the second's result is handed over.
TEST(asset_loader_reload_during_a_load_replaces_it)
{
    FakeWork work;
    AssetLoader loader = work.loader();
    loader.start({"first", "engine"});
    waitStarted(work, 1);
    loader.start({"second", "engine"});
    loader.start({"third", "engine"}); // the newest queued request wins
    CHECK(loader.busy());
    CHECK(work.before == std::vector<std::string>{"first"}); // not started while the first runs
    work.release = 2;
    std::optional<ConvertedAssets> c = waitFor(loader);
    CHECK(c && c->soundNames == std::vector<std::string>{"third"});
    CHECK(work.started == 2);
    CHECK((work.before == std::vector<std::string>{"first", "third"}));
}

// Closing the game mid-load: nothing is handed over, and the loader goes idle once the worker ends.
TEST(asset_loader_cancel_hands_nothing_over)
{
    FakeWork work;
    AssetLoader loader = work.loader();
    loader.start({"game", "engine"});
    waitStarted(work, 1);
    loader.cancel();
    CHECK(!waitFor(loader));
    CHECK(!loader.busy());
    loader.start({"other", "engine"}); // and it can load again
    work.release = 2;
    std::optional<ConvertedAssets> c = waitFor(loader);
    CHECK(c && c->soundNames == std::vector<std::string>{"other"});
}

// Closing the editor mid-load: the destructor stops the worker and waits for it, with nothing
// released by the test (the work ends because it sees the cancel).
TEST(asset_loader_destroyed_mid_load_stops_its_worker)
{
    FakeWork work;
    {
        AssetLoader loader = work.loader();
        loader.start({"game", "engine"});
        waitStarted(work, 1);
    }
    CHECK(work.started == 1);
}
