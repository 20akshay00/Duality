// Tests for sound (step 7a, docs/sound.html): the converter's decoding, mono and
// resampling, mmutil's header, the generated sound.cpp; and audio::, with a test
// bank, against the recording fake platform (effects, music, fades).

#include "duality/audio/audio.h"
#include "duality/tools/sound_converter.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

// A bank for audio::: no real bytes (the fake platform never reads them).
const uint8_t TEST_BANK_BYTES[4] = {};
const SoundEntry TEST_SOUNDS[] = {
    {"fruit/catch", SoundKind::Effect, 5},
    {"music/dark", SoundKind::Music, 0},
    {"music/boss", SoundKind::Music, 1},
};
const SoundBankData TEST_BANK{TEST_BANK_BYTES, 4, TEST_SOUNDS, 3};
const audio::BankRegistration testBank(TEST_BANK);

// Starts the audio state afresh; returns the calls made by `run`.
template <typename F>
std::vector<std::string> calls(F run)
{
    host_platform::reset();
    run();
    return host_platform::counters().audio;
}

void frames(int n)
{
    for (int i = 0; i < n; i++)
        audio::update();
}

using Calls = std::vector<std::string>;

} // namespace

// --- The converter --------------------------------------------------------------------------

TEST(sound_mono_is_the_average_of_the_channels)
{
    const float stereo[] = {1.0f, 0.0f, -0.5f, 0.5f};
    CHECK((toMono(stereo, 2, 2) == std::vector<float>{0.5f, 0.0f}));
}

TEST(sound_resampling_goes_down_never_up)
{
    Pcm in;
    in.rate = 44100;
    in.samples = {0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 0.5f};
    const Pcm half = resample(in, 22050);
    CHECK(half.rate == 22050);
    CHECK((half.samples == std::vector<float>{0.5f, 1.0f, 0.5f})); // averages of pairs
    in.rate = 16000;
    const Pcm same = resample(in, 22050);
    CHECK(same.rate == 16000 && same.samples.size() == 6);
}

TEST(sound_reads_ogg_and_round_trips_wav)
{
    Pcm click;
    std::vector<std::string> errors;
    CHECK(readEffect("tests/data/sounds/click.ogg", click, errors));
    CHECK(errors.empty());
    CHECK(click.rate == 44100);
    CHECK(click.seconds() > 0.05 && click.seconds() < 0.2);

    namespace fs = std::filesystem;
    fs::create_directories("build/tests/sound_files");
    const std::string path = "build/tests/sound_files/click.wav";
    const Pcm stored = resample(click, MAX_SOUND_RATE);
    CHECK(writeWav16(path, stored));
    Pcm back;
    CHECK(readEffect(path, back, errors));
    CHECK(back.rate == 22050 && back.samples.size() == stored.samples.size());
    float worst = 0;
    for (size_t i = 0; i < back.samples.size() && i < stored.samples.size(); i++)
        worst = std::max(worst, std::abs(back.samples[i] - stored.samples[i]));
    CHECK(worst < 1.0f / 16000); // 16-bit rounding only

    CHECK(!readEffect("tests/data/sounds/missing.ogg", back, errors));
}

TEST(sound_files_are_found_and_named_by_path)
{
    namespace fs = std::filesystem;
    const fs::path dir = "build/tests/sound_tree";
    fs::remove_all(dir);
    fs::create_directories(dir / "music");
    fs::create_directories(dir / "fruit");
    std::ofstream(dir / "music" / "dark.xm") << "x";
    std::ofstream(dir / "fruit" / "catch.ogg") << "x";
    std::ofstream(dir / "notes.txt") << "x";
    const std::vector<SoundFile> files = findSoundFiles(dir.string());
    CHECK(files.size() == 2);
    if (files.size() == 2)
    {
        CHECK(files[0].name == "fruit/catch" && files[0].kind == SoundKind::Effect);
        CHECK(files[1].name == "music/dark" && files[1].kind == SoundKind::Music);
    }
    CHECK(findSoundFiles("build/tests/no_such_folder").empty());
}

TEST(sound_mmutil_header_and_generated_cpp)
{
    const auto ids = parseSoundHeader("#define SFX_S0001    5\n#define MOD_M0000    0\n#define MSL_NSONGS    1\n");
    CHECK(ids.size() == 3 && ids.at("SFX_S0001") == 5 && ids.at("MOD_M0000") == 0);

    const std::string cpp = soundToCpp({1, 2, 3}, {{nullptr, SoundKind::Effect, 5}}, {"fruit/catch"});
    CHECK(cpp.find("{\"fruit/catch\", SoundKind::Effect, 5}") != std::string::npos);
    CHECK(cpp.find("BankRegistration") != std::string::npos);
    CHECK(soundToCpp({}, {}, {}).find("BankRegistration") == std::string::npos); // no sounds: no bank
}

// --- audio:: --------------------------------------------------------------------------------

TEST(audio_effects_by_name_with_volume_and_pitch)
{
    CHECK((calls([] {
               audio::init();
               audio::play("fruit/catch");
               audio::play("fruit/catch", 0.5_fx, 2_fx);
           }) == Calls{"init", "effect 5 255 1024", "effect 5 128 2048"}));
    CHECK_PANICS(audio::play("fruit/missing"));
    CHECK_PANICS(audio::play("music/dark"));      // music, not an effect
    CHECK_PANICS(audio::playMusic("fruit/catch")); // an effect, not music
}

TEST(audio_music_starts_and_replaces_at_once)
{
    CHECK((calls([] {
               audio::init();
               audio::playMusic("music/dark");
               audio::playMusic("music/dark"); // already playing: nothing
               audio::playMusic("music/boss", 0, false);
           }) == Calls{"init", "volume 1024", "music 0 loop", "stop", "volume 1024", "music 1 once"}));
    CHECK(std::string(audio::music()) == "music/boss");
    audio::stopMusic();
    CHECK(std::string(audio::music()).empty());
}

TEST(audio_music_fades_out_then_in)
{
    CHECK((calls([] {
               audio::init();
               audio::playMusic("music/dark", 2); // fades in over 2 frames
               frames(2);
           }) == Calls{"init", "volume 0", "music 0 loop", "volume 512", "volume 1024"}));

    CHECK((calls([] {
               audio::playMusic("music/boss", 4); // dark out over 4 frames, then boss in over 4
               CHECK(std::string(audio::music()) == "music/boss");
               frames(8);
           }) == Calls{"volume 768", "volume 512", "volume 256", "volume 0", "stop", "volume 0", "music 1 loop",
                       "volume 256", "volume 512", "volume 768", "volume 1024"}));

    CHECK((calls([] {
               audio::stopMusic(2);
               frames(3); // the third frame does nothing
           }) == Calls{"volume 512", "volume 0", "stop"}));
    CHECK(std::string(audio::music()).empty());
}
