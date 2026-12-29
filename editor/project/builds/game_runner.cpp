#include "editor/project/builds/game_runner.h"

#include "editor/project/builds/build_command.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/pc_tools/remote_messages.h"
#include "dsi_link/send/dsi_choice.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>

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

// Ends a process and, on Windows, everything it started: the build is cmd.exe -> bash -> make ->
// compilers, and ending cmd.exe alone would leave make running.
void killTree(SDL_Process *process)
{
#ifdef _WIN32
    const Sint64 pid = SDL_GetNumberProperty(SDL_GetProcessProperties(process), SDL_PROP_PROCESS_PID_NUMBER, 0);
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
    SDL_KillProcess(process, true);
}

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
    engineProgress_ = {}; // no worker runs here
    worker_ = std::thread([this, request] { work(request); });
}

void GameRunner::stop()
{
    stopping_ = true;
    // A game sent to the DSi has no process here: Stop only ends Play's "running" (D9).
    if (target_ == PlayTarget::DsiWifi && state_ == State::Running)
        state_ = State::Idle;
    std::lock_guard<std::mutex> lock(mutex_);
    if (process_)
        killTree(process_);
}

void GameRunner::killSecondPlayer()
{
    std::lock_guard<std::mutex> lock(mutex_);
    secondPlayerOver_ = true;
    if (secondPlayer_)
        killTree(secondPlayer_);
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
    if (buildStartMillis_ != 0)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        engineProgress_.read({bytes, n});
    }
    partial.append(bytes, n);
    size_t start = 0;
    for (size_t nl; (nl = partial.find('\n', start)) != std::string::npos; start = nl + 1)
    {
        std::string line = partial.substr(start, nl - start);
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (!line.empty() && line.front() == remote_messages::ANSWER_MARK)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            remoteAnswers_.push_back(line.substr(1));
        }
        else if (!line.empty())
            addLine(playLineLevel(line), line);
    }
    partial.erase(0, start);
}

bool GameRunner::sendRemote(const std::string &request)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!remoteInput_)
        return false;
    const std::string line = request + "\n";
    return SDL_WriteIO(remoteInput_, line.data(), line.size()) == line.size();
}

std::vector<std::string> GameRunner::takeRemoteAnswers()
{
    std::vector<std::string> answers;
    std::lock_guard<std::mutex> lock(mutex_);
    answers.swap(remoteAnswers_);
    return answers;
}

int GameRunner::run(const std::vector<std::string> &args, const std::string &folder, std::string *transcript,
                    const EnvironmentChanges &environment, bool remote)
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
    if (remote)
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_Environment *childEnvironment = createChildEnvironment(environment);
    if (childEnvironment)
        SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, childEnvironment);
    SDL_Process *process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (childEnvironment)
        SDL_DestroyEnvironment(childEnvironment);
    if (!process)
    {
        addLine(LogLevel::Error, "Couldn't run " + args.front() + ": " + SDL_GetError());
        return -1;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        process_ = process;
        remoteInput_ = remote ? SDL_GetProcessInput(process) : nullptr;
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
        remoteInput_ = nullptr;
        remoteAnswers_.clear();
    }
    SDL_DestroyProcess(process);
    return stopping_ ? -1 : exitCode;
}

void GameRunner::runSecondPlayer(const std::vector<std::string> &args, const std::string &folder)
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
        addLine(LogLevel::Error, std::string("Couldn't run the second player's game: ") + SDL_GetError());
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        secondPlayer_ = process;
        if (secondPlayerOver_)
            killTree(process);
    }
    SDL_IOStream *out = SDL_GetProcessOutput(process);
    std::string text;
    char buffer[4096];
    bool ended = false;
    while (true)
    {
        const size_t n = out ? SDL_ReadIO(out, buffer, sizeof buffer) : 0;
        text.append(buffer, n);
        for (size_t end; (end = text.find('\n')) != std::string::npos; text.erase(0, end + 1))
        {
            std::string line = text.substr(0, end);
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (!line.empty())
                addLine(playLineLevel(line), "[2] " + line);
        }
        if (n > 0)
            continue;
        if (ended)
            break;
        ended = SDL_WaitProcess(process, false, nullptr);
        if (!ended)
            SDL_Delay(15);
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        secondPlayer_ = nullptr;
    }
    SDL_DestroyProcess(process);
}

void GameRunner::work(PlayRequest r)
{
    const bool exporting = !r.exportFolder.empty();
    if (exporting)
    {
        r.target = PlayTarget::Emulator; // the DS build
        r.scene.clear();                // the start scene
    }
    const bool pc = r.target == PlayTarget::PcHost;
    const bool dsi = r.target == PlayTarget::DsiWifi;
    if (r.alreadyBuilt)
    {
        runGame(r);
        return;
    }
    // The build, as `build pc` / `build [DEBUG=1] START_SCENE=...` in the game's folder.
    std::vector<std::string> makeArguments;
    if (pc)
        makeArguments.push_back("pc");
    if (dsi)
        makeArguments.push_back("DEBUG=1"); // the link to the DSi is in debug builds only (D4)
    if (!pc && !r.scene.empty())
    {
        makeArguments.push_back("START_SCENE=" + r.scene);
        makeArguments.push_back("START_SCENE_OTHER="); // this scene alone
    }
    const std::vector<std::string> build = gameBuildCommand(r.engineFolder, makeArguments);
    std::string shown = pc ? "build pc" : dsi ? "build DEBUG=1" : "build";
    if (!pc && !r.scene.empty())
        shown += " START_SCENE=" + r.scene;
    addLine(LogLevel::Info, std::string(exporting ? "Export: " : "Play: ") + shown);
    std::string transcript;
    const uint64_t buildStart = SDL_GetTicks();
    buildStartMillis_ = buildStart;
    const int built = run(build, r.projectFolder, &transcript, r.buildEnvironment);
    buildStartMillis_ = 0;
    if (!stopping_ && built == 0)
    {
        char took[48];
        snprintf(took, sizeof took, "built in %.1f s", double(SDL_GetTicks() - buildStart) / 1000.0);
        addLine(LogLevel::Info, std::string(exporting ? "Export: " : "Play: ") + took);
    }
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
    if (dsi)
    {
        sendToDsi(r);
        return;
    }
    runGame(r);
}

void GameRunner::runGame(const PlayRequest &r)
{
    const bool pc = r.target == PlayTarget::PcHost;
    std::vector<std::string> game, second; // `second`: empty with one player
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
        if (r.twoPlayers)
        {
            second = game;
            second.insert(second.end(), {"--mute", "--player", "2"});
            game.insert(game.end(), {"--player", "1"});
        }
        game.push_back(remote_messages::HOST_FLAG);
    }
    else
    {
        if (r.emulator.path.empty() || !std::filesystem::exists(utf8Path(r.emulator.path)))
        {
            addLine(LogLevel::Error, "Play: there is no " + (r.emulator.name.empty() ? "emulator" : r.emulator.name) +
                                         " at \"" + r.emulator.path + "\" (Edit > Editor settings, Paths)");
            state_ = State::Idle;
            return;
        }
        std::string rom = r.projectFolder + "/" + r.romName + ".nds";
#ifdef _WIN32
        rom = windowsPath(rom);
#endif
        game = emulatorCommand(r.emulator, rom);
    }
    state_ = State::Running;
    addLine(LogLevel::Info, std::string("Play: running ") + (pc ? "on the PC host" : "in " + r.emulator.name) +
                                (r.scene.empty() ? "" : ", scene " + r.scene) +
                                (second.empty() ? "" : ", two players"));
    std::thread secondPlayer;
    if (!second.empty())
    {
        std::lock_guard<std::mutex> lock(mutex_);
        secondPlayerOver_ = false;
    }
    if (!second.empty())
        secondPlayer = std::thread([this, &second, &r] { runSecondPlayer(second, r.projectFolder); });
    const int code = run(game, r.projectFolder, nullptr, {}, pc);
    if (secondPlayer.joinable())
    {
        killSecondPlayer(); // Play is over with the first game
        secondPlayer.join();
    }
    if (stopping_)
        addLine(LogLevel::Info, "Play stopped");
    else
        addLine(code == 0 ? LogLevel::Info : LogLevel::Error,
                "Play: the game ended" + (code == 0 ? std::string() : " with exit code " + std::to_string(code)));
    state_ = State::Idle;
}

// --- The DSi target (docs/learning/remote-run.html, step R5) ----------------------------------------------

std::optional<DsiQuestion> GameRunner::dsiQuestion()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return question_;
}

void GameRunner::answerDsi(const std::string &mac, uint32_t pairingCode)
{
    std::lock_guard<std::mutex> lock(mutex_);
    question_.reset();
    answer_ = std::make_pair(mac, pairingCode);
}

std::optional<std::string> GameRunner::takeSentDsi()
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::optional<std::string> out;
    out.swap(sentDsi_);
    return out;
}

std::string GameRunner::playStage() const
{
    if (const uint64_t start = buildStartMillis_; start != 0)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        // Once the engine is done, the rest of the build: seconds again.
        if (engineProgress_.compiled() < engineProgress_.total())
            return "Engine " + engineProgress_.text();
        return "Building " + std::to_string((SDL_GetTicks() - start) / 1000) + " s";
    }
    switch (dsiStage_.load())
    {
    case DsiStage::Finding:
        return "Finding DSi";
    case DsiStage::Connecting:
        return "DSi connecting";
    case DsiStage::Sending:
    {
        const uint32_t total = sendBytes_;
        return "DSi " + std::to_string(total ? uint64_t(sentBytes_) * 100 / total : 0) + " %";
    }
    case DsiStage::Saving:
        return "DSi saving";
    default:
        return "";
    }
}

bool GameRunner::dsiGameEnded()
{
    if (target_ != PlayTarget::DsiWifi || state_ != State::Running)
        return false;
    // dlreceive keeps its link up for half a second after a send, before the game starts: a watch
    // connecting then hears dlreceive, though the game is on its way.
    if (SDL_GetTicks() - sentMillis_ < 5000)
        return false;
    state_ = State::Idle;
    return true;
}

void GameRunner::quitOnDsi()
{
    std::string mac;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        mac = runningOnDsi_;
    }
    stop();
    join();
    stopping_ = false;
    state_ = State::Idle;
    worker_ = std::thread([this, mac] {
        addLine(LogLevel::Info, "Play: asking the game on the DSi to quit...");
        std::string error;
        const std::vector<dsi_link::FoundDsi> found = dsi_link::findDsis(1000, error);
        const dsi_link::FoundDsi *dsi = nullptr;
        for (const dsi_link::FoundDsi &each : found)
            if (each.mac == mac)
                dsi = &each;
        if (!dsi)
        {
            addLine(LogLevel::Warning, "Play: the DSi didn't answer; the game may still run there "
                                       "(L+R+START+SELECT quits it)");
            return;
        }
        const std::string problem = dsi_link::sendQuit(dsi->address, dsi_link::loadPairingCode(mac));
        if (problem.empty())
            addLine(LogLevel::Info, "Play: the game on the DSi is quitting (back to dlreceive)");
        else
            addLine(LogLevel::Warning, "Play: the DSi didn't quit: " + problem);
    });
}

bool GameRunner::ask(const DsiQuestion &question, std::string &mac, uint32_t &pairingCode)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        answer_.reset();
        question_ = question;
    }
    for (;;)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stopping_)
            {
                question_.reset();
                return false;
            }
            if (answer_)
            {
                mac = answer_->first;
                pairingCode = answer_->second;
                answer_.reset();
                return !mac.empty() && pairingCode != 0;
            }
        }
        SDL_Delay(30);
    }
}

void GameRunner::sendToDsi(const PlayRequest &r)
{
    auto fail = [&](const std::string &text) {
        dsiStage_ = DsiStage::None;
        addLine(LogLevel::Error, "Play: " + text);
        state_ = State::Idle;
    };
    const std::string romPath = r.projectFolder + "/build/ds-debug/" + r.romName + ".nds";
    std::ifstream file(utf8Path(romPath), std::ios::binary);
    const std::vector<uint8_t> rom((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (rom.empty())
        return fail("the build wrote no " + romPath);

    std::string error;
    addLine(LogLevel::Info, "Play: looking for the DSi on the network...");
    dsiStage_ = DsiStage::Finding;
    const std::vector<dsi_link::FoundDsi> found = dsi_link::findDsis(1000, error);
    dsiStage_ = DsiStage::None;
    if (!error.empty())
        return fail("can't look for the DSi: " + error);
    if (stopping_)
        return fail("stopped");
    const dsi_link::DsiChoice choice = dsi_link::chooseDsi(found, r.dsiMac, dsi_link::loadPairingCode);
    if (choice.kind == dsi_link::DsiChoiceKind::NoneFound)
        return fail("no DSi answered. Is the PC's hotspot on, and dlreceive (or a debug build) running on the DSi?");
    if (choice.kind == dsi_link::DsiChoiceKind::OldLink)
        return fail("the DSi runs an older link (version " + std::to_string(choice.candidates.front().linkVersion) +
                    "): copy the new dsi_link/receive/dlreceive.nds to its SD card and start it");

    std::string mac = choice.chosen.mac;
    uint32_t code = choice.pairingCode;
    bool typed = false;
    DsiQuestion question;
    question.choices = choice.kind == dsi_link::DsiChoiceKind::Several ? choice.candidates
                                                                     : std::vector<dsi_link::FoundDsi>{choice.chosen};
    if (choice.kind != dsi_link::DsiChoiceKind::Chosen)
    {
        if (!ask(question, mac, code))
            return fail("no DSi chosen; nothing sent");
        typed = dsi_link::loadPairingCode(mac) != code;
    }

    for (;;)
    {
        const dsi_link::FoundDsi *target = nullptr;
        for (const dsi_link::FoundDsi &dsi : question.choices)
            if (dsi.mac == mac)
                target = &dsi;
        if (!target)
            return fail("no DSi chosen; nothing sent");
        const std::string who = target->ownerName + "'s DSi (" + target->address + ")";
        addLine(LogLevel::Info, "Play: connecting to " + who + "...");
        sentBytes_ = 0;
        sendBytes_ = uint32_t(rom.size());
        dsiStage_ = DsiStage::Connecting;
        const uint64_t start = SDL_GetTicks();
        int quartersShown = 0;
        // Output gets a line at the start, every quarter, and when all is sent: the DSi then
        // saves the build and reads it back from its SD card before it answers (seconds).
        auto progress = [&](uint32_t sent, uint32_t total) {
            if (dsiStage_ == DsiStage::Connecting)
            {
                dsiStage_ = DsiStage::Sending;
                addLine(LogLevel::Info, "Play: sending " + std::to_string((total + 1023) / 1024) + " KB...");
            }
            sentBytes_ = sent;
            const int quarters = int(uint64_t(sent) * 4 / total);
            if (quarters > quartersShown && quarters < 4)
                addLine(LogLevel::Info, "Play: " + std::to_string(quarters * 25) + " % sent");
            quartersShown = quarters;
            if (sent == total)
            {
                dsiStage_ = DsiStage::Saving;
                addLine(LogLevel::Info, "Play: all sent; the DSi is saving it to its SD card and checking it...");
            }
        };
        const std::string problem = dsi_link::sendRom(target->address, code, rom, progress);
        dsiStage_ = DsiStage::None;
        sendBytes_ = 0;
        if (problem.empty())
        {
            const double seconds = double(SDL_GetTicks() - start) / 1000.0;
            char timing[64];
            snprintf(timing, sizeof timing, " in %.1f s (%.0f KB/s)", seconds,
                     seconds > 0 ? double(rom.size()) / 1024.0 / seconds : 0.0);
            if (typed)
                dsi_link::savePairingCode(mac, code);
            {
                std::lock_guard<std::mutex> lock(mutex_);
                sentDsi_ = mac;
                runningOnDsi_ = mac;
            }
            sentMillis_ = SDL_GetTicks();
            state_ = State::Running;
            addLine(LogLevel::Info, "Play: running on " + who + ", sent" + timing +
                                        (r.scene.empty() ? "" : "; scene " + r.scene) +
                                        ". L+R+START+SELECT on the DSi quits it");
            return;
        }
        // The DSi says "wrong pairing code" (link_server.cpp): ask for the one it shows.
        if (problem.find("pairing code") == std::string::npos || stopping_)
            return fail("couldn't send to " + who + ": " + problem);
        question.choices = {*target};
        question.askCode = true;
        question.why = "The DSi refused code " + std::to_string(code) + ".";
        if (!ask(question, mac, code))
            return fail("nothing sent");
        typed = true;
    }
}
