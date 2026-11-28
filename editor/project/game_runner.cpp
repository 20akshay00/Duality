#include "editor/project/game_runner.h"

#include "editor/document/utf8_path.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <filesystem>

namespace {

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

#ifdef _WIN32
std::string windowsPath(std::string path)
{
    std::replace(path.begin(), path.end(), '/', '\\');
    return path;
}
#endif

} // namespace

LogLevel playLineLevel(const std::string &line)
{
    const std::string l = lower(line);
    if (l.find("error") != std::string::npos || l.find("panic") != std::string::npos ||
        l.find("undefined reference") != std::string::npos)
        return LogLevel::Error;
    if (l.find("warning") != std::string::npos)
        return LogLevel::Warning;
    return LogLevel::Info;
}

GameRunner::~GameRunner()
{
    stop();
    join();
}

void GameRunner::join()
{
    if (worker_.joinable())
        worker_.join();
}

void GameRunner::play(const PlayRequest &request)
{
    stop();
    join();
    stopping_ = false;
    target_ = request.target;
    state_ = State::Building;
    worker_ = std::thread([this, request] { work(request); });
}

void GameRunner::stop()
{
    stopping_ = true;
    std::lock_guard<std::mutex> lock(mutex_);
    if (!process_)
        return;
#ifdef _WIN32
    // The build is cmd.exe -> bash -> make -> compilers: ending cmd.exe alone would leave
    // make running. taskkill ends the whole tree.
    const Sint64 pid = SDL_GetNumberProperty(SDL_GetProcessProperties(process_), SDL_PROP_PROCESS_PID_NUMBER, 0);
    if (pid > 0)
    {
        const std::string pidText = std::to_string(pid);
        const char *args[] = {"taskkill.exe", "/T", "/F", "/PID", pidText.c_str(), nullptr};
        if (SDL_Process *kill = SDL_CreateProcess(args, false))
        {
            SDL_WaitProcess(kill, true, nullptr);
            SDL_DestroyProcess(kill);
        }
    }
#endif
    SDL_KillProcess(process_, true);
}

void GameRunner::poll(OutputLog &log)
{
    std::vector<LogLine> lines;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        lines.swap(pending_);
    }
    for (const LogLine &l : lines)
        log.add(l.level, l.text);
}

void GameRunner::addLine(LogLevel level, const std::string &text)
{
    std::lock_guard<std::mutex> lock(mutex_);
    pending_.push_back({level, text});
}

std::optional<std::string> GameRunner::takeFinishedBuild()
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::optional<std::string> out;
    out.swap(finishedBuild_);
    return out;
}

void GameRunner::addOutput(const char *bytes, size_t n, std::string &partial, std::string *transcript)
{
    if (transcript)
        transcript->append(bytes, n);
    partial.append(bytes, n);
    size_t start = 0;
    for (size_t nl; (nl = partial.find('\n', start)) != std::string::npos; start = nl + 1)
    {
        std::string line = partial.substr(start, nl - start);
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (!line.empty())
            addLine(playLineLevel(line), line);
    }
    partial.erase(0, start);
}

int GameRunner::run(const std::vector<std::string> &args, const std::string &folder, std::string *transcript)
{
    std::vector<const char *> argv;
    for (const std::string &a : args)
        argv.push_back(a.c_str());
    argv.push_back(nullptr);
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)argv.data());
    SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, folder.c_str());
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    SDL_Process *process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!process)
    {
        addLine(LogLevel::Error, "Couldn't run " + args.front() + ": " + SDL_GetError());
        return -1;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        process_ = process;
    }
    if (stopping_)
        SDL_KillProcess(process, true); // Stop came while it started

    // Read until the process itself has ended (as runProcess: a helper it started can keep
    // the pipe open after it is over).
    SDL_IOStream *out = SDL_GetProcessOutput(process);
    std::string partial;
    char buffer[4096];
    int exitCode = -1;
    bool ended = false;
    while (true)
    {
        const size_t n = out ? SDL_ReadIO(out, buffer, sizeof buffer) : 0;
        if (n > 0)
        {
            addOutput(buffer, n, partial, transcript);
            continue;
        }
        if (ended)
            break;
        ended = SDL_WaitProcess(process, false, &exitCode);
        if (!ended)
            SDL_Delay(15);
    }
    if (!partial.empty())
        addLine(playLineLevel(partial), partial);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        process_ = nullptr;
    }
    SDL_DestroyProcess(process);
    return stopping_ ? -1 : exitCode;
}

void GameRunner::work(PlayRequest r)
{
    const bool exporting = !r.exportFolder.empty();
    if (exporting)
    {
        r.target = PlayTarget::MelonDs; // the DS build
        r.scene.clear();                // the start scene
    }
    const bool pc = r.target == PlayTarget::PcHost;
    // The build, as `build pc` / `build START_SCENE=...` in the game's folder.
#ifdef _WIN32
    std::vector<std::string> build = {"cmd.exe", "/c", windowsPath(r.projectFolder + "/build.cmd")};
#else
    std::vector<std::string> build = {"make"};
#endif
    if (pc)
        build.push_back("pc");
    else if (!r.scene.empty())
    {
        build.push_back("START_SCENE=" + r.scene);
        build.push_back("START_SCENE_OTHER="); // this scene alone
    }
    std::string shown = pc ? "build pc" : "build";
    if (!pc && !r.scene.empty())
        shown += " START_SCENE=" + r.scene;
    addLine(LogLevel::Info, std::string(exporting ? "Export: " : "Play: ") + shown);
    std::string transcript;
    const int built = run(build, r.projectFolder, &transcript);
    if (!stopping_)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        finishedBuild_ = std::move(transcript);
    }
    if (stopping_)
    {
        addLine(LogLevel::Info, "Play stopped");
        state_ = State::Idle;
        return;
    }
    if (built != 0)
    {
        addLine(LogLevel::Error, std::string(exporting ? "Export" : "Play") + ": the build failed (see Problems)");
        state_ = State::Idle;
        return;
    }
    if (exporting)
    {
        namespace fs = std::filesystem;
        const fs::path rom = utf8Path(r.projectFolder + "/" + r.romName + ".nds");
        const fs::path to = utf8Path(r.exportFolder) / (r.romName + ".nds");
        std::error_code ec;
        const bool replaced = fs::exists(to, ec);
        fs::copy_file(rom, to, fs::copy_options::overwrite_existing, ec);
        if (ec)
            addLine(LogLevel::Error, "Export: couldn't copy the ROM to " + utf8Text(to) + ": " + ec.message());
        else
        {
            const auto bytes = fs::file_size(to, ec);
            addLine(LogLevel::Info, std::string("Export: ") + (replaced ? "replaced " : "wrote ") + utf8Text(to) + " (" +
                                        std::to_string((bytes + 1023) / 1024) + " KB)");
        }
        state_ = State::Idle;
        return;
    }

    std::vector<std::string> game;
    if (pc)
    {
#ifdef _WIN32
        game.push_back(windowsPath(r.projectFolder + "/build/pc/" + r.romName + ".exe"));
#else
        game.push_back(r.projectFolder + "/build/pc/" + r.romName);
#endif
        if (!r.scene.empty())
            game.insert(game.end(), {"--scene", r.scene});
        game.insert(game.end(), r.hostArgs.begin(), r.hostArgs.end());
    }
    else
    {
        if (!std::filesystem::exists(utf8Path(r.emulator)))
        {
            addLine(LogLevel::Error, "Play: there is no melonDS at " + r.emulator +
                                         " (Edit > Emulator path)");
            state_ = State::Idle;
            return;
        }
        game = {r.emulator, r.projectFolder + "/" + r.romName + ".nds"};
#ifdef _WIN32
        game.back() = windowsPath(game.back());
#endif
    }
    state_ = State::Running;
    addLine(LogLevel::Info, std::string("Play: running ") + (pc ? "on the PC host" : "in the emulator") +
                                (r.scene.empty() ? "" : ", scene " + r.scene));
    const int code = run(game, r.projectFolder);
    if (stopping_)
        addLine(LogLevel::Info, "Play stopped");
    else
        addLine(code == 0 ? LogLevel::Info : LogLevel::Error,
                "Play: the game ended" + (code == 0 ? std::string() : " with exit code " + std::to_string(code)));
    state_ = State::Idle;
}
