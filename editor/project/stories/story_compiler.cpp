#include "editor/project/stories/story_compiler.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/asset_pipeline/stories/story_sources.h"
#include "editor/project/builds/run_process.h"

#include <system_error>

namespace fs = std::filesystem;

namespace {

// Scans the folder this often, and waits this long after a change (an editor may write a file in
// several steps).
constexpr std::chrono::milliseconds SCAN_EVERY{700};
constexpr std::chrono::milliseconds SETTLE{300};

#ifdef _WIN32
constexpr const char *EXE = ".exe";
#else
constexpr const char *EXE = "";
#endif

// Runs the two programs; blocks.
StoryCompileResult compile(const std::string &engine, const std::string &game, const std::string &story)
{
    StoryCompileResult r;
    r.story = story;
    const std::string inklecate = engine + "/toolchain/inklecate/inklecate" + EXE;
    const std::string dlstory = engine + "/build/tools/dlstory" + EXE;
    std::error_code ec;
    for (const std::string &tool : {inklecate, dlstory})
        if (!fs::exists(utf8Path(tool), ec))
        {
            r.output = tool + ": not found. " +
                       (tool == inklecate ? "Put inkle's ink compiler there (bash tools/toolchain/inklecate.sh)."
                                          : "Build the editor again (tools\\editor.cmd build) to make it.");
            return r;
        }
    const std::string out = "build/editor/dialogue/";
    fs::create_directories(utf8Path(game + "/" + out), ec);
    // As the build does: the folder copied with the engine's functions declared, item and flag names checked.
    for (const StorySourceProblem &p :
         prepareStorySources(game + "/dialogue", game + "/" + out + "source", game + "/data"))
        r.output += p.text() + "\n";
    const bool sourcesOk = r.output.empty();
    // inklecate is a .NET program: invariant mode runs it without the ICU library (tools/toolchain/inklecate.sh).
    const EnvironmentChanges noIcu{{"DOTNET_SYSTEM_GLOBALIZATION_INVARIANT", "1"}};
    ProcessResult run = runProcess({inklecate, "-o", out + story + ".ink.json", out + "source/" + story + ".ink"}, "", game, noIcu);
    r.output += run.output;
    if (sourcesOk && run.started && run.exitCode == 0)
    {
        run = runProcess({dlstory, out + story + ".ink.json", out + story + ".bin"}, "", game);
        r.output += run.output;
        r.ok = run.started && run.exitCode == 0;
    }
    if (!run.started)
        r.output += "\ncouldn't run it";
    r.problems = parseBuildProblems(r.output);
    r.jsonPath = game + "/" + out + story + ".ink.json";
    r.binPath = game + "/" + out + story + ".bin";
    return r;
}

} // namespace

StoryCompiler::~StoryCompiler() { join(); }

void StoryCompiler::join()
{
    if (worker_.joinable())
        worker_.join();
}

void StoryCompiler::follow(const std::string &engineFolder, const std::string &gameFolder, const std::string &story)
{
    engine_ = engineFolder;
    game_ = gameFolder;
    story_ = story;
    stamps_.clear();
    scan(); // the files as they are now: this request compiles them
    pending_ = !story.empty();
    changedAt_ = std::chrono::steady_clock::now() - SETTLE;
}

bool StoryCompiler::scan()
{
    std::map<std::string, fs::file_time_type> now;
    std::error_code ec;
    const fs::path root = utf8Path(game_ + "/dialogue");
    if (!game_.empty() && fs::is_directory(root, ec))
        for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec) && it->path().extension() == ".ink")
                now[it->path().generic_string()] = it->last_write_time(ec);
    for (const char *table : {"/data/items.json", "/data/flags.json"}) // names in ink are checked against them
    {
        const fs::path file = utf8Path(game_ + table);
        if (!game_.empty() && fs::is_regular_file(file, ec))
            now[file.generic_string()] = fs::last_write_time(file, ec);
    }
    const bool changed = now != stamps_;
    stamps_ = std::move(now);
    return changed;
}

void StoryCompiler::start()
{
    join(); // the last one has finished; collect its thread
    running_ = true;
    finished_ = false;
    worker_ = std::thread([this, engine = engine_, game = game_, story = story_] {
        StoryCompileResult r = compile(engine, game, story);
        {
            std::lock_guard<std::mutex> lock(resultMutex_);
            result_ = std::move(r);
        }
        finished_ = true;
    });
}

std::optional<StoryCompileResult> StoryCompiler::poll()
{
    std::optional<StoryCompileResult> done;
    if (running_ && finished_)
    {
        running_ = false;
        join();
        std::lock_guard<std::mutex> lock(resultMutex_);
        done = std::move(result_);
        if (done->story != story_) // compiled for a story no longer followed
            done.reset();
    }
    if (story_.empty())
        return done;
    const auto now = std::chrono::steady_clock::now();
    if (now - scannedAt_ >= SCAN_EVERY)
    {
        scannedAt_ = now;
        if (scan())
        {
            pending_ = true;
            changedAt_ = now;
        }
    }
    if (pending_ && !running_ && now - changedAt_ >= SETTLE)
    {
        pending_ = false;
        start();
    }
    return done;
}
