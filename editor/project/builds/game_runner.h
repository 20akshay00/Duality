// GameRunner: Play (docs/editor-plan.md, section 5.13). Builds the game in the background,
// then runs it beside the editor, on one of three targets:
//
//   PC host   `build pc`, then build/pc/NAME.exe [--scene SCENE] --remote: the editor's Remote tree
//             asks it about its nodes on stdin (sendRemote), answers come back among its output
//             lines (takeRemoteAnswers; duality/pc_tools/remote_messages.h)
//             With twoPlayers, the game twice (--player 1 and 2): the first is Play's, with the
//             Remote tree, and the second ends with it.
//   emulator  `build [START_SCENE=SCENE]`, then one of the user's emulators on NAME.nds
//   DSi       `build DEBUG=1 [START_SCENE=SCENE]`, then build/ds-debug/NAME.nds sent over Wi-Fi
//             (docs/learning/remote-run.html, step R5): Find, choose the DSi (dsi_link/send/dsi_choice.h), ask
//             for its pairing code if it has none saved, send. The game then runs on the DSi
//             and the app watches it (DsiWatch). Stop asks the game to quit (back to dlreceive,
//             quitOnDsi); when dlreceive speaks up again, the app ends Play (dsiGameEnded).
//   export    `build`, then NAME.nds copied into a chosen folder (Project > Export ROM)
//
// All write into the Output panel as they go: the build's lines (errors and warnings
// coloured), then the game's (the PC host's log; melonDS's, which includes the game's
// debug::log lines). Play while a game runs stops it first (the PC host's exe can't be
// rebuilt while it runs); Stop ends the build or the game.
//
// One worker thread at a time; the app polls every frame for the lines written since.

#pragma once

#include "editor/output_log/output_log.h"
#include "editor/project/builds/emulator_command.h"
#include "editor/project/builds/engine_compile_progress.h"
#include "editor/project/builds/play_target.h"
#include "editor/project/builds/run_process.h"
#include "dsi_link/send/sender.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

struct SDL_Process;
struct SDL_IOStream;

struct PlayRequest
{
    PlayTarget target = PlayTarget::PcHost;
    std::string projectFolder; // UTF-8, '/' separators
    std::string engineFolder;  // the duality folder the build uses (DUALITY=), same form
    EnvironmentChanges buildEnvironment; // the toolchain the build uses (toolchainEnvironment)
    std::string romName;       // project.json's "name": NAME.nds, build/pc/NAME.exe
    std::string scene;         // "" for the start scene
    EmulatorEntry emulator;    // Emulator only
    std::vector<std::string> hostArgs; // the PC host's debug options ("--shapes" ...; PcHost only)
    bool twoPlayers = false;   // the game twice, as two consoles side by side (PcHost only)
    std::string dsiMac;        // the DSi this project sent to last, "" for none (DsiWifi only)
    bool alreadyBuilt = false; // run what the last build made (a restart after a script was saved; PcHost only)
    std::string exportFolder;  // not "": build the ROM (the start scene) and copy it there, no run
};

// What Play needs from the user before it can send to a DSi: which one (several answered), or
// the pairing code its screen shows (one never paired, or a code the DSi refused).
struct DsiQuestion
{
    std::vector<dsi_link::FoundDsi> choices; // one or more; the first is preselected
    std::string why;                       // "", or why it asks again ("The DSi refused code 1234")
    bool askCode = false;                  // ask for a code even when one is saved
};

class GameRunner
{
public:
    enum class State : unsigned char
    {
        Idle,
        Building,
        Running,
    };

    ~GameRunner(); // stops the build or the game, and waits for the worker

    void play(const PlayRequest &request);
    void stop();
    State state() const { return state_; }
    PlayTarget target() const { return target_; }

    // The lines written since the last call, into `log`.
    void poll(OutputLog &log);
    // PC host target, while the game runs: a request line to the game (remote_messages.h); false when
    // no game is listening.
    bool sendRemote(const std::string &request);
    // The game's answers since the last call, each without its mark.
    std::vector<std::string> takeRemoteAnswers();
    // A build's whole output once it has ended (for the Problems panel), else nullopt.
    std::optional<std::string> takeFinishedBuild();

    // DSi target. The question Play waits on, if any (the app shows it as a window).
    std::optional<DsiQuestion> dsiQuestion();
    // The answer: the DSi's MAC and its pairing code; "" to give up (Play ends).
    void answerDsi(const std::string &mac, uint32_t pairingCode);
    // Stop on the DSi target: asks the game to quit (link Quit), on the worker; Play is over at
    // once, the answer arrives in Output.
    void quitOnDsi();
    // The DSi is back in dlreceive (its watch said so): Play's "running" ends. True if it was running.
    bool dsiGameEnded();
    // The MAC of the DSi a build was just sent to, once (the app remembers it and watches it).
    std::optional<std::string> takeSentDsi();
    // What Play is doing, for the target's label: "Building 12 s" (any target), or
    // "Engine 120/322" while much of the engine is compiled (engine_compile_progress.h); then for the
    // DSi "Finding DSi", "DSi connecting", "DSi 45 %", "DSi saving" (writing and checking it on
    // its SD card); "" when none of these.
    std::string playStage() const;

private:
    void work(PlayRequest request);
    void runGame(const PlayRequest &request);   // after the build, on the worker: until the game ends
    void sendToDsi(const PlayRequest &request); // after the build, on the worker
    // Asks the app, and waits for the answer; false when stopped or given up.
    bool ask(const DsiQuestion &question, std::string &mac, uint32_t &pairingCode);
    // Runs a program to its end, its output line by line into the pending lines; the exit
    // code, or -1 if it couldn't start (or was stopped).
    // `remote`: its stdin is a pipe sendRemote writes to.
    int run(const std::vector<std::string> &args, const std::string &folder, std::string *transcript = nullptr,
            const EnvironmentChanges &environment = {}, bool remote = false);
    // The second player's game, beside the first's until either ends; its lines start with "[2] ".
    void runSecondPlayer(const std::vector<std::string> &args, const std::string &folder);
    void killSecondPlayer();
    void addLine(LogLevel level, const std::string &text);
    void addOutput(const char *bytes, size_t n, std::string &partial, std::string *transcript);
    void join();

    std::thread worker_;
    std::atomic<State> state_{State::Idle};
    std::atomic<PlayTarget> target_{PlayTarget::PcHost};
    std::atomic<bool> stopping_{false};

    mutable std::mutex mutex_; // guards the members below it, except the atomics
    std::vector<LogLine> pending_;
    EngineCompileProgress engineProgress_; // the build's
    SDL_Process *process_ = nullptr; // the build or game running, for Stop
    SDL_Process *secondPlayer_ = nullptr; // the second game (twoPlayers)
    bool secondPlayerOver_ = false;       // the first game ended: the second ends too, even while starting
    SDL_IOStream *remoteInput_ = nullptr; // the PC host's stdin while it runs with --remote
    std::vector<std::string> remoteAnswers_;
    std::optional<std::string> finishedBuild_;
    std::optional<DsiQuestion> question_;                         // asked, not yet answered
    std::optional<std::pair<std::string, uint32_t>> answer_;      // MAC, code
    std::optional<std::string> sentDsi_;
    std::string runningOnDsi_; // the MAC the game runs on (worker writes before Running; read after)
    std::atomic<uint64_t> sentMillis_{0}; // SDL_GetTicks when the last build was sent
    enum class DsiStage : unsigned char { None, Finding, Connecting, Sending, Saving };
    std::atomic<DsiStage> dsiStage_{DsiStage::None};
    std::atomic<uint64_t> buildStartMillis_{0}; // SDL_GetTicks when the build started; 0: none
    std::atomic<uint32_t> sentBytes_{0}, sendBytes_{0};
};

// The level a build or game line is shown at: errors (and panics) red, warnings yellow.
LogLevel playLineLevel(const std::string &line);
