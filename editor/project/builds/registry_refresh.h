// RegistryRefresh: the game's types kept current while the editor runs (docs/editor-plan.md,
// section 5.11, "export variables" without a restart).
//
// The editor can't read a new DL_FIELD without compiling it: the property list is the
// compiled registry's. So it watches the game's source/ folder, and a moment after a
// .h or .cpp file there is saved it runs the game's `build registry` in the background:
// the changed game files are compiled, the converter is linked (the engine's objects are
// shared; the first build with a game's settings compiles them, which takes minutes: engineProgress) and run for build/registry.json only, and dldoc rewrites
// build/docs.json.
// When it succeeds the app reloads the types (the inspector and the add-node dialog
// show the new field); when it fails its output goes to the Output panel.
//
// While the PC host runs with Play's "Restart on save", the same build makes the PC game too
// (setBuildsGame): one make reads the makefile and its thousands of dependencies once, which takes longer
// than compiling a script.
//
// One build at a time; a file saved during a build starts another when it ends. The
// process runs on a thread of its own, so the editor never waits for it. On quit the app
// waits for one that's running (showing so), as a build cut off can leave a truncated
// object file that later builds trust; or abandons it, to run to its end without the editor.

#pragma once

#include "editor/project/builds/engine_compile_progress.h"
#include "editor/project/builds/run_process.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

class RegistryRefresh
{
public:
    ~RegistryRefresh(); // waits for a build that's running, unless abandoned

    // Watch this project's source/ folder ("" stops watching). The files as they are now
    // count as built, unless build/registry.json is missing or older than `engineBuiltAt`
    // (the editor's executable, rebuilt with every engine change): then the engine has types
    // the game's list lacks (a new node type), and a build starts at once.
    // `engineFolder` is the duality folder the build uses (build_command.h).
    void watch(const std::string &projectFolder, const std::string &engineFolder,
               std::filesystem::file_time_type engineBuiltAt = std::filesystem::file_time_type::min());
    // The toolchain the builds use (toolchainEnvironment); the next build takes it.
    void setBuildEnvironment(const EnvironmentChanges &environment) { environment_ = environment; }
    // Whether the next builds make the PC game as well (`build registry pc`).
    void setBuildsGame(bool on) { buildsGame_ = on; }
    // Whether the last build started did.
    bool builtGame() const { return builtGame_; }
    // Why the last build started: the game's sources changed, or the engine is newer.
    bool startedForEngine() const { return forEngine_; }

    enum class Event
    {
        None,
        Started,   // a build began
        Succeeded, // registry.json and docs.json are new: reload the types
        Failed,    // `output` has the build's messages
    };
    // Called every frame: looks at the files (twice a second), starts a build, reports one.
    Event poll(std::string &output);
    bool running() const { return running_; }
    // The build's process is still going (running() stays true until poll reports it).
    bool building() const { return running_ && result_ && !result_->finished; }
    // How far the running build is with compiling the engine; total() is 0 when it hasn't much to compile.
    EngineCompileProgress engineProgress() const;
    // Quitting without waiting: the build goes on in its own process, its messages lost.
    void abandon();
    // The last build's command line, for the log.
    std::string command() const;

private:
    bool scan();  // true if a source file changed since the last scan
    void start();
    void join();

    std::string folder_;
    std::string engine_;
    EnvironmentChanges environment_;
    std::map<std::string, std::filesystem::file_time_type> stamps_;
    std::chrono::steady_clock::time_point lastScan_{}, changedAt_{};
    bool pending_ = false; // a change not built yet
    bool forEngine_ = false; // the pending build is for a newer engine
    bool buildsGame_ = false, builtGame_ = false;

    // What the worker thread writes. Shared, so an abandoned thread outlives this object
    // safely.
    struct BuildResult
    {
        std::mutex mutex;
        std::string output;
        EngineCompileProgress engine;
        int exitCode = 0;
        std::atomic<bool> finished{false};
    };
    std::shared_ptr<BuildResult> result_;
    std::thread worker_;
    std::atomic<bool> running_{false};
};
