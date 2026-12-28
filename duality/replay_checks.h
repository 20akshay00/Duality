// A list of replays in one ROM: `build CHECKS=replays/checks.list`, for checking a game on a console in one go.
//
// Each line of the list names a start scene (two joined by + for both screens), an input script beside the
// list, and maybe a frame to run on to and save slots to erase first:
//
//     lifts         lifts_ride.txt
//     delve         delve_dig.txt    1050  erase=delve
//     title+menu    hub_tour.txt
//
// The ROM plays them in turn. After each it reports the frame times and a checksum of the game's state
// (nodes/lockstep/state_checksum.h). The same build gives the same checksums on every console, so a run in
// melonDS says what a DSi should reach: tools/compare_checks.py compares two reports. The report goes to the
// card as duality_checks.txt, written again after every line so that a hang shows where it was, and to the
// log, which a debug build sends over Wi-Fi.
//
// Its saves are in a folder of their own (data/NAME_checks), so the game's stay as they are. The report starts with how
// many times the ROM has run, from a save: 2 or more says that saves survive a restart.

#pragma once

struct ReplayCheckScript
{
    const char *name; // its file's name, as the list has it
    const char *text;
};

// Called by the build's generated file while the program starts; its first frame panics if the list or a
// script has a mistake. Always true.
bool startReplayChecks(const char *list, const ReplayCheckScript *scripts, int count);
