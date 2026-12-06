// Where Play runs the game (game_runner.h); the editor's settings remember the choice.

#pragma once

enum class PlayTarget : unsigned char
{
    PcHost,
    MelonDs,
    DsiWifi, // a debug build sent to a DSi over Wi-Fi (docs/learning/remote-run.html, step R5)
};
