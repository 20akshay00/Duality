#include "editor/project/builds/registry_refresh.h"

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

std::string RegistryRefresh::command()
{
#ifdef _WIN32
    return "build.cmd registry";
#else
    return "make registry";
#endif
}

void RegistryRefresh::watch(const std::string &projectFolder, fs::file_time_type engineBuiltAt)
{
    folder_ = projectFolder;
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
    finished_ = false;
    const std::string folder = folder_;
    worker_ = std::thread([this, folder] {
#ifdef _WIN32
        // The script by its full path, with Windows separators (cmd.exe doesn't take '/'); it
        // changes to its own folder itself.
        std::string script = folder + "/build.cmd";
        for (char &ch : script)
            if (ch == '/')
                ch = '\\';
        const std::vector<std::string> args = {"cmd.exe", "/c", script, "registry"};
#else
        const std::vector<std::string> args = {"make", "registry"};
#endif
        ProcessResult run = runProcess(args, "", folder);
        std::string output = run.started ? std::move(run.output) : "couldn't run " + command() + ": " + run.output;
        const int code = run.exitCode;
        {
            std::lock_guard<std::mutex> lock(resultMutex_);
            output_ = std::move(output);
            exitCode_ = code;
        }
        finished_ = true;
    });
}

RegistryRefresh::Event RegistryRefresh::poll(std::string &output)
{
    if (folder_.empty())
        return Event::None;
    const auto now = std::chrono::steady_clock::now();

    if (running_ && finished_)
    {
        running_ = false;
        join();
        std::lock_guard<std::mutex> lock(resultMutex_);
        output = output_;
        return exitCode_ == 0 ? Event::Succeeded : Event::Failed;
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
