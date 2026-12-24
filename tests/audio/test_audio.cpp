// Tests for sound (steps 7a and 7c, docs/learning/sound.html): the converter's decoding,
// mono and resampling, mmutil's header, the generated sound.cpp; audio::, with a
// test bank, against the recording fake platform (effects, music, fades, jingles);
// AudioStreamPlayer and Sound properties in scene files.

#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/asset_pipeline/sound/sound_converter.h"
#include "duality/asset_pipeline/sound/stream_encoder.h"
#include "duality/audio/audio.h"
#include "duality/audio/music_stream.h"
#include "duality/core/hash.h"
#include "duality/nodes/audio/audio_stream_player.h"
#include "duality/nodes/object/registry.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

// A bank for audio::: no real bytes (the fake platform never reads them).
const uint8_t TEST_BANK_BYTES[4] = {};
const SoundEntry TEST_SOUNDS[] = {
    {"fruit/catch", SoundKind::Effect, 5, 20}, // 20 frames long
    {"music/dark", SoundKind::Music, 0},
    {"music/boss", SoundKind::Music, 1},
    {"music/title", SoundKind::Stream, 0}, // a recording in the ROM's files: sounds/music/title.dls
};
const SoundBankData TEST_BANK{TEST_BANK_BYTES, 4, TEST_SOUNDS, 4};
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

    const std::string cpp = soundToCpp({1, 2, 3}, {{nullptr, SoundKind::Effect, 5, 31}}, {"fruit/catch"});
    CHECK(cpp.find("{\"fruit/catch\", SoundKind::Effect, 5, 31}") != std::string::npos);

    Pcm half;
    half.rate = 22050;
    half.samples.resize(11025); // half a second
    CHECK(effectLengthFrames(half) == 30);
    half.samples.resize(11026); // a little more: rounded up
    CHECK(effectLengthFrames(half) == 31);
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
    CHECK(audio::music() == audio::find("music/boss"));
    audio::stopMusic();
    CHECK(audio::music() == nullptr);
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
               CHECK(audio::music() == audio::find("music/boss"));
               frames(8);
           }) == Calls{"volume 768", "volume 512", "volume 256", "stop", "volume 0", "music 1 loop",
                       "volume 256", "volume 512", "volume 768", "volume 1024"}));

    CHECK((calls([] {
               audio::stopMusic(2);
               frames(3); // the third frame does nothing
           }) == Calls{"volume 512", "stop"})); // (no "volume 0": the song stops)
    CHECK(audio::music() == nullptr);
}

TEST(audio_asking_for_a_fading_song_turns_the_fade_around)
{
    calls([] {
        audio::init();
        audio::playMusic("music/dark"); // full
    });
    CHECK((calls([] {
               audio::stopMusic(4); // leaving: 768, 512 ...
               frames(2);
               audio::playMusic("music/dark", 4); // ... asked for again: back up from 512
               frames(2);
           }) == Calls{"volume 768", "volume 512", "volume 768", "volume 1024"}));
    CHECK(audio::music() == audio::find("music/dark"));
    audio::stopMusic();
}

TEST(audio_a_song_that_doesnt_loop_ends_by_itself)
{
    calls([] {
        audio::init();
        audio::playMusic("music/boss", 0, false);
        host_platform::counters().musicPlaying = false; // reported as over at once...
        frames(3);                                     // ... but ignored for the first frames
    });
    CHECK(audio::music() == audio::find("music/boss") && audio::musicEnded() == nullptr);
    frames(1);
    CHECK(audio::music() == nullptr);
    CHECK(audio::musicEnded() == audio::find("music/boss"));
    CHECK(audio::musicEnded() == nullptr); // reported once
}

TEST(audio_jingles_duck_the_music)
{
    std::vector<std::string> log = calls([] {
        audio::init();
        audio::playMusic("music/dark");
        audio::playJingle(*audio::find("music/boss"));
        frames(8); // the music goes down to a quarter in 8 frames
    });
    CHECK(log.size() > 4 && log[3] == "jingle volume 1024" && log[4] == "jingle 1");
    CHECK(log.back() == "volume 256");
    CHECK(audio::jingle() == audio::find("music/boss"));

    log = calls([] {
        host_platform::counters().jinglePlaying = false;
        frames(8); // ended: the music comes back up
    });
    CHECK(log.back() == "volume 1024");
    CHECK(audio::jingle() == nullptr && audio::jingleEnded() == audio::find("music/boss"));
    audio::stopMusic();
}

// --- AudioStreamPlayer ---------------------------------------------------------------------------

namespace {
struct FinishCounter : Node
{
    int count = 0;
    void onFinished(AudioStreamPlayer &) { count++; }
};
} // namespace

TEST(player_effect_restarts_and_finishes)
{
    calls([] { audio::init(); });
    AudioStreamPlayer p;
    p.setStream(audio::find("fruit/catch"));
    FinishCounter counter;
    p.finished.connect<&FinishCounter::onFinished>(&counter);
    SceneTree tree;
    tree.setRoot(p);
    CHECK((calls([&] {
               p.play();
               p.play(); // one at a time: the first is stopped
           }) == Calls{"effect 5 255 1024 kept", "stop effect 105", "effect 5 255 1024 kept"}));
    CHECK(p.playing());
    for (int i = 0; i < 19; i++) // its 20 frames, counted from the second play()
    {
        tree.process();
        audio::update();
    }
    CHECK(p.playing() && counter.count == 0);
    audio::update();
    tree.process();
    CHECK(!p.playing() && counter.count == 1);
    CHECK(audio::effectFrames(*audio::find("fruit/catch"), 2_fx) == 10); // twice the pitch: half as long
}

TEST(player_music_autoplays_and_fades_out_on_leaving)
{
    calls([] { audio::init(); });
    Node root;
    AudioStreamPlayer music;
    music.setStream(audio::find("music/dark"));
    music.autoplay = true;
    music.fade = 2;
    root.addChild(music);
    SceneTree tree;
    CHECK((calls([&] { tree.setRoot(root); }) == Calls{"volume 0", "music 0 loop"}));
    CHECK(music.playing());
    frames(2);
    CHECK((calls([&] {
               root.removeChild(music); // leaving the tree: fade out over `fade`
               frames(2);
           }) == Calls{"volume 512", "stop"}));
    CHECK(!music.playing());
}

TEST(player_stream_is_a_sound_property_in_scene_files)
{
    const char *json = R"({ "nodes": [
        { "name": "music", "type": "AudioStreamPlayer",
          "props": { "stream": "music/dark", "autoplay": true, "fade": 30 } } ] })";
    ConvertResult r = convertScene(json); // checked against the sounds compiled in (the test bank)
    CHECK(r.ok());
    ConvertResult bad = convertScene(R"({ "nodes": [
        { "name": "music", "type": "AudioStreamPlayer", "props": { "stream": "music/drak" } } ] })");
    CHECK(!bad.ok() && bad.errors[0].find("unknown sound") != std::string::npos &&
          bad.errors[0].find("music/dark") != std::string::npos); // suggested
    CHECK(convertScene(R"({ "nodes": [ { "name": "m", "type": "AudioStreamPlayer",
        "props": { "stream": "music/new" } } ] })", {}, {}, {}, {"music/new"}).ok()); // a game's list

    const TypeInfo *t = registry::find("AudioStreamPlayer");
    CHECK(t && t->findProperty("stream") && t->findProperty("stream")->type == PropType::Sound);
    CHECK(audio::find(core::hashName("music/dark")) == audio::find("music/dark"));
}

TEST(play_music_streams_a_recording)
{
    MultiPcm pcm;
    pcm.rate = 16000;
    pcm.samples.assign(3000, 0.25f);
    const Calls c = calls([&] {
        host_platform::counters().romFiles["sounds/music/title.dls"] = encodeStream(pcm, 0);
        audio::init();
        audio::playMusic("music/title", 0, false);
        CHECK(audio::music() == audio::find("music/title") && music_stream::active());
        std::vector<int16_t> out(4000);
        host_platform::counters().pcmFill(out.data(), 4000); // past its end
        frames(5);
        CHECK(audio::musicEnded() == audio::find("music/title") && !audio::music());
        audio::playMusic("music/title");
        audio::playMusic("music/dark"); // a module replaces the stream
        CHECK(!music_stream::active());
    });
    CHECK(c[0] == "init" && std::find(c.begin(), c.end(), std::string("stream 16000 1")) != c.end());
    CHECK(std::find(c.begin(), c.end(), std::string("stop stream")) != c.end());
    CHECK(c.back() == "music 0 loop");
}
