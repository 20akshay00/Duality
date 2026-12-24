// Tests for panning and the game's volumes (docs/engine-pieces-plan.md, E2): what audio:: sends the
// platform, the three player nodes, and the left and right levels the PC host mixes.

#include "duality/audio/audio.h"
#include "duality/nodes/2d/canvas/camera2d.h"
#include "duality/nodes/2d/canvas/canvas_layer.h"
#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/audio/audio_stream_player.h"
#include "duality/nodes/audio/audio_stream_player2d.h"
#include "duality/nodes/audio/audio_stream_player3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/platform/pc/ds_sound/chip_mixer.h"
#include "duality/platform/pc/ds_sound/sample_mixer.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

using Calls = std::vector<std::string>;

ChipSound tone()
{
    ChipSound s;
    s.attack = 0;
    s.sustain = 30;
    s.decay = 0;
    return s;
}
const ChipSound CHIPS[] = {tone()};
const uint8_t BYTES[4] = {};
const SoundEntry SOUNDS[] = {
    {"door", SoundKind::Effect, 5, 20}, // 20 frames long; the fake platform's handle: 105
    {"song", SoundKind::Music, 0},
    {"clear", SoundKind::Music, 1},
    {"beep", SoundKind::Chip, 0, 30},
};
const SoundBankData BANK{BYTES, 4, SOUNDS, 4, CHIPS, 1};

// audio:: afresh with this file's bank, and the other tests' bank afterwards.
struct UseBank
{
    const SoundBankData *before = audio::bank();
    UseBank()
    {
        audio::BankRegistration use(BANK);
        host_platform::reset();
        audio::init();
        host_platform::counters().audio.clear();
    }
    ~UseBank()
    {
        audio::stopMusic();
        if (before)
            audio::BankRegistration restore(*before);
    }
};

// The calls since the last one.
Calls taken()
{
    Calls c = host_platform::counters().audio;
    host_platform::counters().audio.clear();
    return c;
}

// A frame, as the app loop runs it.
void frame(SceneTree &tree)
{
    tree.process();
    tree.propagate();
    tree.updateCameras(tree.layoutFor(ScreenLayout{}));
    audio::update();
}

// The loudest left and right samples of a mix.
struct Peaks
{
    int left = 0, right = 0;
};
Peaks peaks(const std::vector<int8_t> &mix)
{
    Peaks p;
    for (size_t i = 0; i + 1 < mix.size(); i += 2)
    {
        p.left = std::max(p.left, std::abs(int(mix[i])));
        p.right = std::max(p.right, std::abs(int(mix[i + 1])));
    }
    return p;
}

} // namespace

TEST(pan_reaches_the_platform_for_every_kind_of_effect)
{
    UseBank bank;
    audio::play("door", 1, 1, -1);
    audio::play("door", 1, 1, 0.5_fx);
    audio::play("door", 1, 1, 1);
    audio::play("door", 1, 1, 3); // beyond the right speaker: the right speaker
    audio::play("door");
    CHECK((taken() == Calls{"effect 5 255 1024 pan 0", "effect 5 255 1024 pan 192", "effect 5 255 1024 pan 255",
                            "effect 5 255 1024 pan 255", "effect 5 255 1024"}));
    const int chip = audio::startEffect(*audio::find("beep"), 1, 1, -1);
    audio::update();
    audio::setEffectLevels(chip, 1, 1);
    audio::update();
    const Calls c = taken();
    CHECK(c.size() == 2 && c[0].ends_with(" pan 0") && c[1].starts_with("chip set 8 ") && c[1].ends_with(" pan 127"));
    audio::stopEffect(chip);
}

TEST(effects_volume_scales_new_effects_and_the_players)
{
    UseBank bank;
    audio::setEffectsVolume(0.5_fx);
    audio::play("door", 0.5_fx);
    CHECK((taken() == Calls{"effect 5 64 1024"}));
    audio::setEffectsVolume(2); // at most 1
    CHECK(audio::effectsVolume() == 1);

    AudioStreamPlayer p;
    p.setStream(audio::find("door"));
    SceneTree tree;
    tree.setRoot(p);
    p.play();
    audio::update();
    audio::update();
    CHECK(!audio::needsFrame());
    taken();
    audio::setEffectsVolume(0);
    CHECK(taken().empty());
    audio::update();
    CHECK(audio::needsFrame()); // an idle game wakes for one frame, in which the player follows
    tree.process();
    CHECK((taken() == Calls{"levels 105 0"}));
    audio::update();
    CHECK(!audio::needsFrame());
    tree.process();
    CHECK(taken().empty()); // sent once
}

TEST(music_volume_scales_songs_fades_and_jingles)
{
    UseBank bank;
    audio::setMusicVolume(0.5_fx);
    audio::playMusic("song", 2, true, 0.5_fx);
    audio::update();
    audio::update();
    CHECK((taken() == Calls{"volume 0", "music 0 loop", "volume 128", "volume 256"}));
    audio::setMusicVolume(1);
    audio::update();
    CHECK((taken() == Calls{"volume 512"}));
    audio::playJingle(*audio::find("clear"));
    CHECK((taken() == Calls{"jingle volume 1024", "jingle 1"}));
    host_platform::counters().jinglePlaying = true;
    audio::setMusicVolume(0);
    audio::update();
    const Calls c = taken();
    CHECK(std::find(c.begin(), c.end(), std::string("jingle volume 0")) != c.end());
    CHECK(c.back() == "volume 0");
    audio::stopJingle();
    audio::init(); // a restarted game has its volumes back
    CHECK(audio::musicVolume() == 1 && audio::effectsVolume() == 1);
}

TEST(player_volume_and_pan_follow_while_it_plays)
{
    UseBank bank;
    AudioStreamPlayer p;
    p.setStream(audio::find("door"));
    p.pan = -0.5_fx;
    SceneTree tree;
    tree.setRoot(p);
    p.play();
    CHECK((taken() == Calls{"effect 5 255 1024 kept pan 64"}));
    frame(tree);
    CHECK(taken().empty()); // nothing changed: nothing sent
    p.pan = 0.5_fx;
    p.volume = 0.5_fx;
    frame(tree);
    CHECK((taken() == Calls{"levels 105 128 pan 192"}));
    p.stop();
    taken();

    AudioStreamPlayer song;
    song.setStream(audio::find("song"));
    tree.setRoot(song);
    song.play();
    taken();
    song.volume = 0.25_fx;
    frame(tree);
    CHECK((taken() == Calls{"volume 256"}));
    CHECK(song.playing());
}

TEST(player_2d_pans_and_fades_by_its_place_on_the_screen)
{
    UseBank bank;
    AudioStreamPlayer2D p;
    p.setStream(audio::find("door"));
    p.maxDistance = 128;
    p.position = {128, 96}; // the middle of the top screen
    SceneTree tree;
    tree.setRoot(p);
    tree.propagate();
    p.play();
    CHECK((taken() == Calls{"effect 5 255 1024 kept"}));
    p.position = {192, 96}; // halfway to the right edge, half of maxDistance away
    tree.propagate();
    tree.process();
    CHECK((taken() == Calls{"levels 105 128 pan 192"}));
    p.position = {0, 256 + 96}; // the left edge of the bottom screen: at maxDistance, silent
    tree.propagate();
    tree.process();
    CHECK((taken() == Calls{"levels 105 0 pan 0"}));
    CHECK(p.playing());
    for (int i = 0; i < 21; i++) // its 20 frames, and the one that notices the end
        frame(tree);
    CHECK(!p.playing());
}

TEST(player_2d_hears_through_the_camera_and_waits_for_its_first_view)
{
    UseBank bank;
    Node root;
    AudioStreamPlayer2D world, hud;
    CanvasLayer layer;
    Camera2D camera;
    camera.position = {1000, 500};
    camera.screens = Screens::Top;
    for (AudioStreamPlayer2D *p : {&world, &hud})
    {
        p->setStream(audio::find("door"));
        p->maxDistance = 256;
        p->autoplay = true;
    }
    world.position = {1000 + 64, 500};
    hud.position = {64, 96};
    root.addChild(world);
    root.addChild(layer);
    layer.addChild(hud);
    root.addChild(camera); // after the sounds
    SceneTree tree;
    tree.setRoot(root);
    CHECK(taken().empty() && world.playing());
    frame(tree); // the HUD's sound needs no camera: 64 pixels left of the middle, a quarter of the way
    CHECK((taken() == Calls{"effect 5 191 1024 kept pan 64"}));
    frame(tree); // the camera has a view now
    CHECK((taken() == Calls{"effect 5 191 1024 kept pan 192"}));
}

TEST(player_3d_pans_along_the_cameras_right)
{
    UseBank bank;
    Node3D root;
    Camera3D camera;
    AudioStreamPlayer3D p;
    p.setStream(audio::find("door"));
    p.maxDistance = 8;
    p.position = {4, 0, 0};
    root.addChild(camera);
    root.addChild(p);
    SceneTree tree;
    tree.setRoot(root);
    tree.propagate();
    p.play();
    CHECK((taken() == Calls{"effect 5 128 1024 kept pan 255"})); // straight to the right, half as far as it's heard
    p.position = {0, 0, -4}; // straight ahead
    tree.propagate();
    tree.process();
    CHECK((taken() == Calls{"levels 105 128"}));
    p.position = {0.5_fx, 0, 0}; // half a metre to the right: not all the way
    tree.propagate();
    tree.process();
    const Calls near = taken();
    CHECK(near.size() == 1 && near[0].ends_with(" pan 192"));
    p.position = {500, 0, 0};
    tree.propagate();
    tree.process();
    CHECK((taken() == Calls{"levels 105 0"}));
}

TEST(positional_players_refuse_music)
{
    UseBank bank;
    AudioStreamPlayer2D p;
    p.setStream(audio::find("song"));
    SceneTree tree;
    tree.setRoot(p);
    CHECK_PANICS(p.play());
}

// --- The PC host's mix ------------------------------------------------------------------------

TEST(pc_mix_pans_chip_channels)
{
    auto mixed = [](int pan) {
        ChipMixer m;
        m.start(8, false, 3520, 127, pan, 3);
        std::vector<int8_t> out(2 * 1024, 0);
        m.mix(out.data(), 1024, 32768);
        return peaks(out);
    };
    CHECK(mixed(64).left == 16 && mixed(64).right == 16); // as loud as a recorded effect, centred
    CHECK(mixed(0).left == 32 && mixed(0).right == 0);
    CHECK(mixed(127).left == 0 && mixed(127).right == 32);
    CHECK(mixed(96).left == 8 && mixed(96).right == 24);
}

TEST(pc_mix_pans_recordings_while_they_play)
{
    const std::vector<int8_t> loud(4096, 100);
    SampleMixer m;
    const int handle = m.play(loud.data(), int(loud.size()), 8192, 255, 0, 1024, 32768);
    auto next = [&] {
        std::vector<int8_t> out(2 * 256, 0);
        m.mix(out.data(), 256);
        return peaks(out);
    };
    CHECK(next().left == 24 && next().right == 0);
    m.setLevels(handle, 255, 128);
    CHECK(next().left == 12 && next().right == 12);
    m.setLevels(handle, 128, 255);
    CHECK(next().left == 0 && next().right == 12);
    m.stop(handle);
    CHECK(next().left == 0 && next().right == 0);
    m.setLevels(handle, 255, 128); // ended: nothing
    CHECK(next().right == 0);
}
