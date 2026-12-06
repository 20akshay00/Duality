// Scene transitions (step 8b, docs/learning/transitions.html section 4): the player's
// timing and effects, input muting, and SceneTree swapping scenes while covered.

#include "duality/asset_pipeline/scenes/scene_writer.h"
#include "duality/audio/audio.h"
#include "duality/core/input/input.h"
#include "duality/nodes/object/registry.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/tree/transition.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <vector>

namespace {

using Phase = TransitionPlayer::Phase;

struct TestScene
{
    std::vector<uint8_t> bytes;
    SceneData data;
    TestScene(const char *name, const char *rootName) : data{name, nullptr, 0}
    {
        SceneWriter w;
        w.addNode("Node2D", rootName);
        bytes = w.bytes();
        data.bytes = bytes.data();
        data.size = uint32_t(bytes.size());
    }
};

const TestScene sceneA("transition_a", "a");
const TestScene sceneB("transition_b", "b");
const TestScene sceneC("transition_c", "c");
scenes::Registrar registerA{sceneA.data}, registerB{sceneB.data}, registerC{sceneC.data};

ScreenEffects effectsOf(const TransitionPlayer &p, ScreenEffects scene = {})
{
    p.apply(scene);
    return scene;
}

// One frame of the app loop, as far as transitions go.
void frame(SceneTree &tree)
{
    tree.process();
    tree.updateTransition();
    tree.applySceneChange();
}

} // namespace

TEST(transition_fade_closes_then_opens)
{
    TransitionPlayer p;
    CHECK(effectsOf(p) == ScreenEffects{}); // nothing running: no effect
    CHECK(p.start(Transition::fade(4)));
    CHECK(p.phase() == Phase::Out && p.closed() == 0);

    int levels[4];
    bool due[4];
    for (int i = 0; i < 4; i++)
    {
        due[i] = p.step();
        levels[i] = effectsOf(p).brightness;
    }
    CHECK(levels[0] == -4 && levels[1] == -8 && levels[2] == -12 && levels[3] == -16);
    CHECK(!due[0] && !due[1] && !due[2] && due[3]); // the swap is due on the covered frame
    CHECK(p.step() && p.closed() == 256);           // until it happens, it stays covered

    p.beginIn();
    CHECK(p.phase() == Phase::In && effectsOf(p).brightness == -16);
    for (int expected : {-12, -8, -4})
    {
        p.step();
        CHECK(effectsOf(p).brightness == expected);
    }
    p.step();
    CHECK(!p.active() && effectsOf(p) == ScreenEffects{});
}

TEST(transition_fade_to_white_and_scene_brightness)
{
    TransitionPlayer p;
    p.start(Transition::fade(2, Fade::White));
    p.step();
    CHECK(effectsOf(p).brightness == 8);
    ScreenEffects dimmer{};
    dimmer.brightness = 12; // the scene's is further towards white: it stays
    CHECK(effectsOf(p, dimmer).brightness == 12);
    dimmer.brightness = -6; // a scene dim (colour effect) is untouched
    dimmer.effect = ColorEffect::Darken;
    dimmer.level = 10;
    const ScreenEffects e = effectsOf(p, dimmer);
    CHECK(e.brightness == 8 && e.effect == ColorEffect::Darken && e.level == 10);
}

TEST(transition_mosaic_grows_then_fades)
{
    TransitionPlayer p;
    p.start(Transition::mosaic(8));
    std::vector<int> sizes, levels;
    for (int i = 0; i < 8; i++)
    {
        p.step();
        sizes.push_back(effectsOf(p).mosaic);
        levels.push_back(effectsOf(p).brightness);
    }
    // covered = 32 * frame; size = 1 + min(15, covered * 20 / 256); fade over the second half
    CHECK((sizes == std::vector<int>{3, 6, 8, 11, 13, 16, 16, 16}));
    CHECK((levels == std::vector<int>{0, 0, 0, 0, -4, -8, -12, -16}));
    ScreenEffects coarse{};
    coarse.mosaic = 16; // the scene's own mosaic, coarser: kept
    p.beginIn();
    CHECK(effectsOf(p, coarse).mosaic == 16);
}

TEST(transition_requests_during_out_are_refused_and_in_turns_around)
{
    TransitionPlayer p;
    p.start(Transition::fade(4));
    p.step();
    CHECK(!p.start(Transition::fade(2, Fade::White))); // the first request wins
    CHECK(p.transition().to == Fade::Black);

    while (!p.step())
    {
    }
    p.beginIn(); // opening over 4 frames
    p.step();    // covered 192
    CHECK(p.closed() == 192);
    CHECK(p.start(Transition::fade(8))); // during "in": close again from here
    CHECK(p.phase() == Phase::Out && p.closed() == 192);
    p.step();
    CHECK(p.closed() == 224);
}

TEST(transition_options_and_limits)
{
    const Transition t = Transition::fade(20).in(10).keepMusic();
    CHECK(t.kind == Transition::Kind::Fade && t.outFrames == 20 && t.inFrames == 10 && t.keepsMusic);
    CHECK(Transition::cut().kind == Transition::Kind::Cut);
    CHECK_PANICS(Transition::fade(0));
    CHECK_PANICS(Transition::mosaic(70000));
    TransitionPlayer p;
    CHECK_PANICS(p.start(Transition::cut()));

    p.start(Transition::fade(4).in(0)); // no "in": open at once after the swap
    while (!p.step())
    {
    }
    p.beginIn();
    CHECK(!p.active());
}

TEST(input_mute_hides_input_but_keeps_tracking_it)
{
    input::RawInput raw;
    input::update(raw);
    raw.buttons = uint32_t(input::Button::A);
    raw.touching = true;
    raw.touchX = 40;
    input::setMuted(true);
    input::update(raw);
    CHECK(!input::pressed(input::Button::A) && !input::held(input::Button::A));
    CHECK(!input::touch().held && !input::touch().pressed && input::touch().x == 40);

    input::update(raw); // still held when the mute ends: not pressed again
    input::setMuted(false);
    CHECK(input::held(input::Button::A) && !input::pressed(input::Button::A) && input::touch().held);
    input::update(input::RawInput{});
    CHECK(input::released(input::Button::A));
}

TEST(scene_tree_swaps_scenes_while_covered)
{
    host_platform::reset();
    audio::init();
    audio::playMusic("music/dark");
    SceneTree tree;
    tree.loadScene(sceneA.data);

    tree.changeScene("transition_b", Transition::fade(3));
    CHECK(tree.transitioning() && tree.mutesInput()); // its scene's input, for the stage to mute
    CHECK(audio::music() == nullptr); // fading out with the picture
    frame(tree);
    frame(tree);
    CHECK(tree.currentScene() == &sceneA.data); // the old scene runs during "out"
    tree.changeScene("transition_c", Transition::fade(3));
    frame(tree); // covered: swapped at the end of this frame
    CHECK(tree.currentScene() == &sceneB.data); // B, not C: the second request was ignored
    CHECK(tree.transition().phase() == Phase::In && tree.transition().closed() == 256);
    CHECK(!tree.mutesInput());
    frame(tree);
    frame(tree);
    frame(tree);
    CHECK(!tree.transitioning());
    audio::stopMusic();
}

TEST(scene_tree_cut_wins_and_keep_music)
{
    host_platform::reset();
    audio::init();
    audio::playMusic("music/dark");
    SceneTree tree;
    tree.loadScene(sceneA.data);

    tree.changeScene("transition_b", Transition::mosaic(10).keepMusic());
    CHECK(audio::music() == audio::find("music/dark")); // not faded
    frame(tree);
    tree.changeScene("transition_c"); // a cut (the PC host's reload, F5): at once
    CHECK(!tree.transitioning()); // the scene changes at the end of the frame
    frame(tree);
    CHECK(tree.currentScene() == &sceneC.data);

    tree.changeScene(sceneA.data, Transition::fade(1).in(2)); // one frame out
    frame(tree);
    CHECK(tree.currentScene() == &sceneA.data && tree.transition().phase() == Phase::In);
    audio::stopMusic();
}

// A slide moves the picture: out away from its side, in from it; across the hinge, each
// screen's picture towards the other screen (+y on the top screen) and back in from it.
TEST(transition_slide_shifts_the_picture)
{
    TransitionPlayer p;
    int dx, dy;
    p.slideShift(Engine::Main, false, dx, dy);
    CHECK(dx == 0 && dy == 0); // idle

    CHECK(p.start(Transition::slide(4, Side::Left)));
    p.step();
    p.step();
    p.slideShift(Engine::Main, false, dx, dy);
    CHECK(dx == 128 && dy == 0); // half way out, to the right
    p.step();
    p.step();
    p.beginIn();
    p.slideShift(Engine::Main, false, dx, dy);
    CHECK(dx == -256); // the new picture starts beyond the left edge
    p.step();
    p.step();
    p.slideShift(Engine::Main, false, dx, dy);
    CHECK(dx == -128);

    TransitionPlayer h;
    CHECK(h.start(Transition::slide(2)));
    h.step();
    h.slideShift(Engine::Main, false, dx, dy); // the main engine on top: down
    CHECK(dx == 0 && dy == 96);
    h.slideShift(Engine::Sub, false, dx, dy); // the sub engine on the bottom: up
    CHECK(dy == -96);
    h.step();
    h.beginIn(); // swapped: the main engine on the bottom comes in from above
    h.slideShift(Engine::Main, true, dx, dy);
    CHECK(dy == -192);
    h.slideShift(Engine::Sub, true, dx, dy);
    CHECK(dy == 192);

    // The effects: the shift, and a mask over what it uncovers that keeps effects outside.
    DisplayState display;
    display.mainOnBottom = true; // swapped: the sub engine on top
    ScreenLayout layout;
    h.step(); // half way in
    h.apply(display, layout);
    const ScreenEffects &e = display[Engine::Sub].effects;
    CHECK(e.slideY == 96 && e.mask && e.maskKeepsEffects);
    CHECK(e.mask->lines[95] != 0 && e.mask->lines[96] == 0); // lines 0..95 uncovered
}
