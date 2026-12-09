// ToolchainInstall: duality's own toolchain installed or removed (docs/toolchain-plan.md, D2 and D3).
//
// A Linux or macOS full zip carries package files, and tools/toolchain/install.sh installs them into
// toolchain/wonderful, offline: the editor runs it when that folder doesn't exist yet, and for
// Edit > Reinstall toolchain. Remove toolchain deletes the whole toolchain/ folder, on every system,
// so nothing of it is left (the plan's hygiene rule); only unzipping the full zip again brings it back.
//
// One job at a time, on a thread of its own: an install takes about a minute, and deleting a
// Windows toolchain's 20,000 files several seconds.

#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <thread>

class ToolchainInstall
{
public:
    ~ToolchainInstall(); // waits for a job that's running

    void install(const std::string &engineFolder); // runs tools/toolchain/install.sh (Linux, macOS)
    void remove(const std::string &engineFolder);  // deletes engineFolder/toolchain
    bool running() const { return running_; }

    enum class Event
    {
        None,
        Installed,
        Removed,
        Failed, // `output` says why
    };
    // Called every frame: the job that ended since the last call, with its output.
    Event poll(std::string &output);

private:
    template <typename Job> void start(Event success, Job job);

    std::thread worker_;
    std::atomic<bool> running_{false}, finished_{false};
    std::mutex resultMutex_;
    Event result_ = Event::None;
    std::string output_;
};
