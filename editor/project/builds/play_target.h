// Where Play runs the game (game_runner.h); the editor's settings remember the choice.

#pragma once

enum class PlayTarget : unsigned char
{
    PcHost,
    Emulator, // one of the user's emulators, by name (emulator_command.h; the settings' playEmulator)
    DsiWifi, // a debug build sent to a DSi over Wi-Fi (docs/learning/remote-run.html, step R5)
};
