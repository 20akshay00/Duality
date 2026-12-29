#include "editor/project/builds/registry_refresh.h"

#include "editor/project/builds/build_command.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "editor/project/builds/run_process.h"

#include <filesystem>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr auto SCAN_EVERY = std::chrono::milliseconds(500);
constexpr auto SETTLE = std::chrono::milliseconds(300); // an editor may write a file in steps

bool isSource(const fs::path &p)
{
    const std::string ext = p.extension().string();
    return ext == ".h" || ext == ".hpp" || ext == ".cpp" || ext == ".cc";
}

} // namespace

RegistryRefresh::~RegistryRefresh() { join(); }

void RegistryRefresh::join()
{
    if (worker_.joinable())
        worker_.join();
}

void RegistryRefresh::abandon()
{
    if (worker_.joinable())
        worker_.detach();
}

EngineCompileProgress RegistryRefresh::engineProgress() const
{
    if (!running_ || !result_)
        return {};
    std::lock_guard<std::mutex> lock(result_->mutex);
    return result_->engine;
}

std::string RegistryRefresh::command() const
{
#ifdef _WIN32
    return builtGame_ ? "build.cmd registry pc" : "build.cmd registry";
#else
    return builtGame_ ? "make registry pc" : "make registry";
#endif
}

void RegistryRefresh::watch(const std::string &projectFolder, const std::string &engineFolder,
                            fs::file_time_type engineBuiltAt)
{
    folder_ = projectFolder;
    engine_ = engineFolder;
    stamps_.clear();
    pending_ = false;
    forEngine_ = false;
    if (folder_.empty())
        return;
    scan(); // what's there now is what the last build saw
    std::error_code ec;
    const fs::path registry = utf8Path(folder_ + "/build/registry.json");
    const fs::file_time_type built = fs::last_write_time(registry, ec);
    if (ec || built < engineBuiltAt)
    {
        pending_ = forEngine_ = true;
        changedAt_ = std::chrono::steady_clock::now() - SETTLE;
    }
}

bool RegistryRefresh::scan()
{
    std::map<std::string, fs::file_time_type> now;
    std::error_code ec;
    const fs::path root = utf8Path(folder_ + "/source");
    if (fs::is_directory(root, ec))
        for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec) && isSource(it->path()))
                now[it->path().generic_string()] = it->last_write_time(ec);
    const bool changed = now != stamps_;
    stamps_ = std::move(now);
    return changed;
}

void RegistryRefresh::start()
{
    join(); // the last one has finished; collect its thread
    running_ = true;
    result_ = std::make_shared<BuildResult>();
    const std::string folder = folder_;
    builtGame_ = buildsGame_;
    std::vector<std::string> targets = {"registry"};
    if (builtGame_)
        targets.push_back("pc");
    const std::vector<std::string> args = gameBuildCommand(engine_, targets);
    const EnvironmentChanges environment = environment_;
    worker_ = std::thread([result = result_, folder, args, environment, shown = command()] {
        ProcessResult run = runProcess(args, "", folder, environment, [&](std::string_view piece) {
            std::lock_guard<std::mutex> lock(result->mutex);
            result->engine.read(piece);
        });
        std::string output = run.started ? std::move(run.output) : "couldn't run " + shown + ": " + run.output;
        {
            std::lock_guard<std::mutex> lock(result->mutex);
            result->output = std::move(output);
            result->exitCode = run.exitCode;
        }
        result->finished = true;
    });
}

RegistryRefresh::Event RegistryRefresh::poll(std::string &output)
{
    if (folder_.empty())
        return Event::None;
    const auto now = std::chrono::steady_clock::now();

    if (running_ && result_->finished)
    {
        running_ = false;
        join();
        std::lock_guard<std::mutex> lock(result_->mutex);
        output = result_->output;
        return result_->exitCode == 0 ? Event::Succeeded : Event::Failed;
    }

    if (now - lastScan_ >= SCAN_EVERY)
    {
        lastScan_ = now;
        if (scan())
        {
            if (!pending_)
                forEngine_ = false;
            pending_ = true;
            changedAt_ = now;
        }
    }
    if (pending_ && !running_ && now - changedAt_ >= SETTLE)
    {
        pending_ = false;
        start();
        return Event::Started;
    }
    return Event::None;
}
