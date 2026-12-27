// A new game (docs/editor-plan.md, section 11, P2): the folder the project list's "New game..." makes,
// and the per-user record of the engine's folder that the new game's build.cmd and run.cmd read.
//
// A new game names no engine path in its files, so it can live anywhere: the editor passes its own
// engine to every build (builds/build_command.h), and from a terminal build.cmd reads the folder the
// editor wrote at its last start. A new game starts with no scenes (the engine runs one with empty
// screens); the editor makes the first (P3).

#pragma once

#include <string>

// The file, in the editor's per-user settings folder (EditorSettings::folder()), holding the engine's
// folder in the OS's own spelling (backslashes on Windows) on one line. build.cmd reads it as
// %APPDATA%\duality\editor\engine_folder.txt, SDL_GetPrefPath's folder on Windows.
inline constexpr const char *ENGINE_FOLDER_RECORD = "engine_folder.txt";

// Writes the record ("" when written, else why not). `engineFolder` is UTF-8 with '/' separators.
std::string writeEngineFolderRecord(const std::string &settingsFolder, const std::string &engineFolder);

// The ROM's and the folder's name made from what was typed (project.json's "name" rule: lower-case
// letters, digits, '_' and '-'): "My Game!" -> "my_game". "" if nothing usable is left.
std::string newGameName(const std::string &typed);

// Makes the game `typed` (its title as typed; the folder and ROM name newGameName's) in `parentFolder`:
// project.json, input.json, icon.bmp (a copy of the engine's tools/icon.bmp, for the user to edit),
// source/, scenes/, Makefile, build.cmd, run.cmd. "" when made, `gameFolder` then its folder ('/'
// separators); else why not, and nothing is left behind. An existing folder is never touched.
// `agentNotes` adds notes for coding agents: AGENTS.md (a copy of the engine's
// tools/new_game/game_agents.md) and a CLAUDE.md that imports it, for Claude Code.
std::string createGame(const std::string &parentFolder, const std::string &typed, const std::string &engineFolder,
                       bool agentNotes, std::string &gameFolder);
