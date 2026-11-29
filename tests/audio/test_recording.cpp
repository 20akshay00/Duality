// Recordings (audio/recording.h): recording into the game's buffer, stopping by itself when
// it's full, playback as an effect; and the console's battery and backlight (platform/os.h).

#include "duality/audio/audio.h"
#include "duality/platform/os.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <string>

TEST(audio_records_into_the_games_buffer_and_stops_when_full)
{
    static RecordingBuffer<1024> clip;
    host_platform::reset();
    audio::init();
    audio::startRecording(clip);
    host_platform::Counters &c = host_platform::counters();
    CHECK(c.micActive && c.recordTo == clip.samples() && c.recordCapacity == 1024);
    CHECK(audio::recording() == &clip);
    // Playback's header room (platform::SAMPLES_HEADER_BYTES) is inside the buffer, right before the samples.
    const auto at = reinterpret_cast<const uint8_t *>(clip.samples()) - reinterpret_cast<const uint8_t *>(&clip);
    CHECK(at >= platform::SAMPLES_HEADER_BYTES && reinterpret_cast<uintptr_t>(clip.samples()) % 4 == 0);

    c.recorded = 500; // the microphone has written this much
    audio::update();
    CHECK(clip.length() == 500 && audio::recording() == &clip);
    c.recorded = 1024;
    audio::update();
    CHECK(clip.length() == 1024 && audio::recording() == nullptr && c.recordTo == nullptr); // full: stopped

    c.audio.clear();
    CHECK(audio::playRecording(clip, 0.5_fx, 2_fx) == 200);
    CHECK((c.audio == std::vector<std::string>{"samples 1024 8192 128 2048"}));
    CHECK(audio::recordingFrames(clip) == 7 && audio::recordingFrames(clip, 2_fx) == 4); // 125 ms: 7 frames

    audio::startRecording(clip); // again: over what it held
    CHECK(clip.length() == 0);
    c.recorded = 3;
    audio::stopRecording();
    CHECK(clip.length() == 3 && audio::recording() == nullptr);
    CHECK(audio::playRecording(clip) == 0); // less than a word: nothing to play
}

TEST(os_battery_is_asked_at_most_once_a_second)
{
    host_platform::Counters &c = host_platform::counters();
    c.battery = 9 | 0x80;
    c.vblanks += 1000; // long after any earlier test's read
    const int before = c.batteryReads;
    const os::Battery b = os::battery();
    CHECK(b.level == 9 && b.charging && !b.low() && c.batteryReads == before + 1);
    c.battery = 2;
    c.vblanks += 30;
    CHECK(os::battery().level == 9 && c.batteryReads == before + 1); // half a second: the last answer
    c.vblanks += 30;
    CHECK(os::battery().low() && !os::battery().charging && c.batteryReads == before + 2);
    CHECK(os::setBacklight(3) == 3 && c.backlight == 3);
}
