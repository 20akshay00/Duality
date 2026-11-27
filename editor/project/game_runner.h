// GameRunner: Play (docs/editor-plan.md, section 5.13). Builds the game in the background,
// then runs it beside the editor, on one of two targets:
//
//   PC host   `build pc`, then build/pc/NAME.exe [--scene SCENE]
//   melonDS   `build [START_SCENE=SCENE]`, then the emulator on NAME.nds
//   export    `build`, then NAME.nds copied into a chosen folder (Project > Export ROM)
//
// Both write into the Output panel as they go: the build's lines (errors and warnings
// coloured), then the game's (the PC host's log; melonDS's, which includes the game's
// debug::log lines). Play while a game runs stops it first (the PC host's exe can't be
// rebuilt while it runs); Stop ends the build or the game.
//
// One worker thread at a time; the app polls every frame for the lines written since.

#pragma once

#include "editor/app/output_log.h"

#include <atomic>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

struct SDL_Process;

enum class PlayTarget : unsigned char
{
    PcHost,
    MelonDs,
};

struct PlayRequest
{
    PlayTarget target = PlayTarget::PcHost;
    std::string projectFolder; // UTF-8, '/' separators
    std::string romName;       // project.json's "name": NAME.nds, build/pc/NAME.exe
    std::string scene;         // "" for the start scene
    std::string emulator;      // melonDS's path (MelonDs only)
    std::vector<std::string> hostArgs; // the PC host's debug options ("--shapes" ...; PcHost only)
    std::string exportFolder;  // not "": build the ROM (the start scene) and copy it there, no run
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
    // A build's whole output once it has ended (for the Problems panel), else nullopt.
    std::optional<std::string> takeFinishedBuild();

private:
    void work(PlayRequest request);
    // Runs a program to its end, its output line by line into the pending lines; the exit
    // code, or -1 if it couldn't start (or was stopped).
    int run(const std::vector<std::string> &args, const std::string &folder, std::string *transcript = nullptr);
    void addLine(LogLevel level, const std::string &text);
    void addOutput(const char *bytes, size_t n, std::string &partial, std::string *transcript);
    void join();

    std::thread worker_;
    std::atomic<State> state_{State::Idle};
    std::atomic<PlayTarget> target_{PlayTarget::PcHost};
    std::atomic<bool> stopping_{false};

    std::mutex mutex_; // guards the two below
    std::vector<LogLine> pending_;
    SDL_Process *process_ = nullptr; // the build or game running, for Stop
    std::optional<std::string> finishedBuild_;
};

// The level a build or game line is shown at: errors (and panics) red, warnings yellow.
LogLevel playLineLevel(const std::string &line);
