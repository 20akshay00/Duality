// Import settings for a sound: per-file options for the sound converter, in a file beside
// it with the same name and ".import.json", as art has (docs/learning/sound.html). PC only.
//
//     sounds/music/title.mp3
//     sounds/music/title.import.json    { "loopStart": 12.5 }
//
// stream     true: a recording plays as music, streamed from the ROM's files; false: it's an
//            effect, in RAM. Without it, a recording longer than 10 seconds is streamed.
//            (Modules are always music in RAM: this key is an error on one.)
// loopStart  a streamed recording's loop point, in seconds from its start (default 0): a
//            looping song goes back there after its end, so an intro plays once.
// rate       the highest sample rate kept, in Hz (effects: default and at most 22050;
//            streams: default and at most 32768). Lower: smaller, duller.
// mono       a streamed recording mixed down to one channel: half the size. (Effects are
//            always mono.)
//
// A missing file means the defaults; an unknown key is an error.

#pragma once

#include <string>
#include <vector>

struct SoundImportSettings
{
    int stream = -1;       // -1: by length; 0: an effect; 1: streamed
    double loopStart = 0;  // seconds
    int rate = 0;          // Hz; 0: the default for its kind
    bool mono = false;
};

constexpr double STREAM_SECONDS = 10; // recordings longer than this are streamed by default

// Whether a recording of `seconds` with these settings is streamed music (else an effect).
inline bool isStreamed(const SoundImportSettings &s, double seconds)
{
    return s.stream >= 0 ? s.stream == 1 : seconds > STREAM_SECONDS;
}

// The settings for a sound file (defaults if it has none). False, with errors as
// "path: error: ...", if the file isn't valid.
bool readSoundImportSettings(const std::string &soundPath, SoundImportSettings &out, std::vector<std::string> &errors);
bool parseSoundImportSettings(const std::string &text, const std::string &path, SoundImportSettings &out,
                              std::vector<std::string> &errors);
