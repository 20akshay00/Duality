// Chip sounds (audio/chip_sound.h, docs/learning/sound.html "Chip sounds"): the pitch table, the
// per-frame stepping (envelope, slide, arpeggio, repeat), the emulated channel, the channel
// allocation through audio::, the .sfx.json file, the converter and the presets.

#include "duality/asset_pipeline/sound/chip_sound_file.h"
#include "duality/asset_pipeline/sound/chip_sound_presets.h"
#include "duality/asset_pipeline/sound/sound_converter.h"
#include "duality/audio/audio.h"
#include "duality/audio/chip_channels.h"
#include "duality/audio/chip_voice.h"
#include "duality/nodes/audio/audio_stream_player.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/pc/ds_sound/psg_channel.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

using Calls = std::vector<std::string>;

ChipSound blip()
{
    ChipSound s;
    s.attack = 0;
    s.sustain = 2;
    s.decay = 0;
    return s;
}

const ChipSound CHIPS[] = {blip(), [] {
                               ChipSound s = blip();
                               s.wave = ChipWave::Noise;
                               return s;
                           }()};
const SoundEntry CHIP_SOUNDS[] = {
    {"ui/blip", SoundKind::Chip, 0, 2},
    {"ui/crash", SoundKind::Chip, 1, 2},
};
const SoundBankData CHIP_BANK{nullptr, 0, CHIP_SOUNDS, 2, CHIPS, 2};

// audio:: with the chip bank for the test's length (the other tests' bank afterwards).
struct UseChipBank
{
    const SoundBankData *before = audio::bank();
    UseChipBank() { audio::BankRegistration use(CHIP_BANK); }
    ~UseChipBank()
    {
        if (before)
            audio::BankRegistration restore(*before);
    }
};

} // namespace

TEST(chip_rate_follows_equal_temperament)
{
    CHECK(chipRate(69 << 16) == 3520); // A4: 440 Hz x 8 steps
    CHECK(chipRate(81 << 16) == 7040); // an octave up
    CHECK(chipRate(57 << 16) == 1760);
    CHECK(chipRate((69 << 16) + (1 << 15)) == 3623); // a quarter tone up: 440 x 2^(1/24) x 8 = 3622.9
    CHECK(chipRate(0) == 0);                        // 8 Hz: below the lowest tone
    CHECK(chipRate(-5) == 0);
    CHECK(chipRate(140 << 16) == CHIP_MAX_RATE); // above the highest: the highest
}

TEST(chip_voice_envelope_shapes_the_volume_and_ends)
{
    ChipSound s;
    s.attack = 2;
    s.sustain = 2;
    s.decay = 2;
    s.volume = 4096;
    s.punch = 0;
    ChipVoice v;
    v.start(s, 1, 1);
    std::vector<int> volumes;
    for (ChipVoice::Frame f = v.step(); f.playing; f = v.step())
        volumes.push_back(f.volume);
    CHECK((volumes == std::vector<int>{0, 64, 127, 127, 127, 64}));
    CHECK(chipSoundFrames(s) == 6 && !v.playing());

    s.punch = 4096; // the sustain starts twice as loud, falling to full
    s.volume = 1024;
    v.start(s, 1, 1);
    v.step();
    v.step();
    CHECK(v.step().volume == 64); // 1/4 x 2
    CHECK(v.step().volume == 48); // 1/4 x 1.5
}

TEST(chip_voice_slides_jumps_and_repeats)
{
    ChipSound s = blip();
    s.sustain = 5;
    s.slide = 1 << 16;    // a semitone a frame
    s.arpeggioFrame = 2;  // up an octave at frame 2
    s.arpeggio = 12 << 16;
    s.repeatFrames = 3;   // and from the start again at frame 3
    ChipVoice v;
    v.start(s, 1, 1);
    std::vector<int> rates;
    for (ChipVoice::Frame f = v.step(); f.playing; f = v.step())
        rates.push_back(f.rate);
    CHECK((rates == std::vector<int>{chipRate(69 << 16), chipRate(70 << 16), chipRate(83 << 16), chipRate(69 << 16),
                                     chipRate(70 << 16)}));

    // pitch 2: an octave up
    v.start(s, 1, 2);
    CHECK(v.step().rate == 2 * 3520);
}

TEST(chip_voice_ends_when_it_slides_below_the_lowest_tone)
{
    ChipSound s = blip();
    s.sustain = 60;
    s.pitch = 30 << 16;   // 46 Hz
    s.slide = -(4 << 16); // 30, 26, 22 (29 Hz: too low)
    ChipVoice v;
    v.start(s, 1, 1);
    CHECK(v.step().playing && v.step().playing);
    CHECK(!v.step().playing && !v.playing());
}

TEST(chip_voice_duty_sweeps_within_its_range)
{
    ChipSound s = blip();
    s.sustain = 10;
    s.duty = 1 << 8;
    s.dutySweep = 1 << 8; // an eighth a frame
    ChipVoice v;
    v.start(s, 1, 1);
    std::vector<int> duties;
    for (ChipVoice::Frame f = v.step(); f.playing; f = v.step())
        duties.push_back(f.duty);
    CHECK((duties == std::vector<int>{0, 1, 2, 3, 4, 5, 6, 6, 6, 6}));
}

TEST(psg_square_is_high_for_duty_plus_one_eighths)
{
    PsgChannel c;
    c.start(false, 8, 127, 1); // one step a sample; 2 of 8 high
    std::vector<int> out;
    for (int i = 0; i < 16; i++)
        out.push_back(c.next(8));
    const int H = 0x7FFF, L = -0x7FFF;
    CHECK((out == std::vector<int>{H, H, L, L, L, L, L, L, H, H, L, L, L, L, L, L}));
    c.set(8, 0, 1);
    CHECK(c.next(8) == 0);
    c.stop();
    CHECK(!c.active() && c.next(8) == 0);
}

TEST(psg_noise_repeats_every_32767_steps)
{
    PsgChannel c;
    c.start(true, 1, 127, 0);
    std::vector<int> first;
    for (int i = 0; i < 32767; i++)
        first.push_back(c.next(1));
    int ones = 0;
    for (int v : first)
        ones += v > 0;
    CHECK(ones > 16000 && ones < 16800); // about half high
    bool same = true;
    for (int i = 0; i < 32767; i++)
        same = same && c.next(1) == first[size_t(i)];
    CHECK(same);
}

TEST(audio_plays_chip_sounds_on_their_own_channels)
{
    UseChipBank bank;
    host_platform::reset();
    audio::init();
    CHECK((host_platform::counters().audio == Calls{"init", "reserve chip channels 49920"})); // 8, 9, 14, 15
    host_platform::reset();
    audio::play("ui/blip");
    audio::play("ui/blip");
    audio::play("ui/crash");
    const int kept = audio::startEffect(*audio::find("ui/blip")); // both square channels busy: the older is cut off
    CHECK((host_platform::counters().audio == Calls{"chip 8 square 3520 64 3", "chip 9 square 3520 64 3",
                                                    "chip 14 noise 3520 64 3", "chip 8 square 3520 64 3"}));
    host_platform::reset();
    audio::update(); // the first frames stay a frame
    CHECK(host_platform::counters().audio.empty());
    audio::update();
    CHECK((host_platform::counters().audio == Calls{"chip set 8 3520 64 3", "chip set 9 3520 64 3",
                                                    "chip set 14 3520 64 3"}));
    host_platform::reset();
    audio::stopEffect(kept);
    audio::update();
    CHECK((host_platform::counters().audio == Calls{"chip stop 8", "chip stop 9", "chip stop 14"}));
    CHECK(audio::effectFrames(*audio::find("ui/blip"), 2_fx) == 2); // pitch doesn't change a chip sound's length
    CHECK_PANICS(audio::playMusic("ui/blip"));
}

TEST(player_plays_a_chip_sound_and_finishes)
{
    UseChipBank bank;
    audio::init();
    AudioStreamPlayer p;
    p.setStream(audio::find("ui/crash"));
    SceneTree tree;
    tree.setRoot(p);
    host_platform::reset();
    p.play();
    CHECK((host_platform::counters().audio == Calls{"chip 14 noise 3520 64 3"}));
    audio::update();
    tree.process();
    CHECK(p.playing());
    audio::update();
    tree.process();
    CHECK(!p.playing());
}

TEST(chip_sound_file_reads_writes_and_compiles)
{
    ChipSoundSettings s;
    std::vector<std::string> errors;
    CHECK(parseChipSound(R"({ "wave": "noise", "frequency": 220, "slide": 60, "sustain": 0.1, "duty": 2 })", "a.sfx.json",
                         s, errors));
    CHECK(s.wave == ChipWave::Noise && s.frequency == 220 && s.duty == 2 && s.decay == 0.2); // decay: its default
    ChipSoundSettings back;
    CHECK(parseChipSound(writeChipSound(s), "b.sfx.json", back, errors) && errors.empty());
    CHECK(writeChipSound(back) == writeChipSound(s));

    const ChipSound c = compileChipSound(s);
    CHECK(c.wave == ChipWave::Noise && c.sustain == 6 && c.decay == 12 && c.duty == 2 * 256);
    CHECK(c.slide == 65536);                       // 60 semitones a second: one a frame
    CHECK(chipRate(c.pitch) == 1760);              // 220 Hz x 8
    CHECK(compileChipSound({}).volume == 2048);    // the default: half

    CHECK(!parseChipSound(R"({ "wave": "sine" })", "c.sfx.json", s, errors));
    CHECK(!parseChipSound(R"({ "frequency": 20000 })", "c.sfx.json", s, errors));
    CHECK(!parseChipSound(R"({ "duty": 2.5 })", "c.sfx.json", s, errors));
    CHECK(!parseChipSound(R"({ "pitch": 3 })", "c.sfx.json", s, errors));
    CHECK(errors.size() == 4 && errors[3].find("unknown key 'pitch'") != std::string::npos);
}

TEST(chip_sound_preview_is_as_long_as_the_sound)
{
    ChipSoundSettings s;
    s.sustain = 0.5;
    s.decay = 0.5;
    const Pcm pcm = renderChipSound(compileChipSound(s));
    CHECK(pcm.rate == 32768 && pcm.samples.size() == 32768);
    float peak = 0;
    for (float v : pcm.samples)
        peak = std::max(peak, v);
    CHECK(peak > 0.49f && peak < 0.51f); // volume 0.5
}

TEST(chip_sounds_are_found_and_generated)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "duality_chip_test";
    fs::remove_all(root);
    fs::create_directories(root / "ui");
    std::ofstream(root / "ui" / "blip.sfx.json") << writeChipSound({});
    const std::vector<SoundFile> files = findSoundFiles(root.generic_string());
    CHECK(files.size() == 1 && files[0].name == "ui/blip" && files[0].kind == SoundKind::Chip);
    fs::remove_all(root);

    const std::string cpp = soundToCpp({}, {{nullptr, SoundKind::Chip, 0, 18}}, {"ui/blip"}, {compileChipSound({})});
    CHECK(cpp.find("{\"ui/blip\", SoundKind::Chip, 0, 18}") != std::string::npos);
    CHECK(cpp.find("static const ChipSound dlChipSounds[]") != std::string::npos);
    CHECK(cpp.find("dlSoundEntries, 1, dlChipSounds, 1}") != std::string::npos);
}

TEST(chip_presets_are_repeatable_and_valid)
{
    for (int k = 0; k < CHIP_PRESET_COUNT; k++)
        for (uint32_t seed = 1; seed < 40; seed++)
        {
            const ChipSoundSettings s = chipPreset(ChipPreset(k), seed);
            CHECK(writeChipSound(s) == writeChipSound(chipPreset(ChipPreset(k), seed)));
            ChipSoundSettings back;
            std::vector<std::string> errors;
            CHECK(parseChipSound(writeChipSound(s), "p.sfx.json", back, errors)); // within every range
            const ChipSoundSettings m = mutateChipSound(s, seed);
            CHECK(parseChipSound(writeChipSound(m), "m.sfx.json", back, errors));
            CHECK(!renderChipSound(compileChipSound(s)).samples.empty());
        }
    CHECK(writeChipSound(chipPreset(ChipPreset::Laser, 1)) != writeChipSound(chipPreset(ChipPreset::Laser, 2)));
    CHECK(chipPreset(ChipPreset::Explosion, 3).wave == ChipWave::Noise);
}
