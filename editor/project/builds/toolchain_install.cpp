#include "editor/project/builds/toolchain_install.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "editor/project/builds/run_process.h"

#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

ToolchainInstall::~ToolchainInstall()
{
    if (worker_.joinable())
        worker_.join();
}

// `job` returns "" on success, else why it failed.
template <typename Job> void ToolchainInstall::start(Event success, Job job)
{
    if (running_)
        return;
    if (worker_.joinable())
        worker_.join(); // the last one has finished; collect its thread
    running_ = true;
    finished_ = false;
    worker_ = std::thread([this, success, job] {
        std::string output;
        const bool ok = job(output);
        {
            std::lock_guard<std::mutex> lock(resultMutex_);
            result_ = ok ? success : Event::Failed;
            output_ = std::move(output);
        }
        finished_ = true;
        running_ = false;
    });
}

void ToolchainInstall::install(const std::string &engineFolder)
{
    start(Event::Installed, [engineFolder](std::string &output) {
        ProcessResult run = runProcess({"bash", engineFolder + "/tools/toolchain/install.sh"}, "", engineFolder);
        output = run.started ? std::move(run.output) : "couldn't run bash: " + run.output;
        return run.started && run.exitCode == 0;
    });
}

void ToolchainInstall::remove(const std::string &engineFolder)
{
    start(Event::Removed, [engineFolder](std::string &output) {
        const fs::path folder = utf8Path(engineFolder) / "toolchain";
        std::error_code error;
        fs::remove_all(folder, error);
        if (error)
        {
            // Windows won't delete a read-only file, and MSYS2 has some: make every file writable, then again.
            error.clear();
            for (const fs::directory_entry &entry : fs::recursive_directory_iterator(folder, error))
                fs::permissions(entry.path(), fs::perms::owner_write, fs::perm_options::add, error);
            error.clear();
            fs::remove_all(folder, error);
        }
        if (error)
            output = "couldn't delete " + utf8Text(folder) + ": " + error.message();
        return !error;
    });
}

ToolchainInstall::Event ToolchainInstall::poll(std::string &output)
{
    if (!finished_.exchange(false))
        return Event::None;
    std::lock_guard<std::mutex> lock(resultMutex_);
    output = std::move(output_);
    return result_;
}
