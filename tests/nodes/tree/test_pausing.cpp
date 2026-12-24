// Pausing (docs/engine-pieces-plan.md, E1): which nodes run while the game is paused, during a hit-stop
// and in slow motion; what waits with them; and what a node that was held reads from input::.

#include "duality/core/input/input.h"
#include "duality/core/input/player_input.h"
#include "duality/nodes/2d/canvas/camera2d.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/gui/button.h"
#include "duality/nodes/object/coroutine.h"
#include "duality/nodes/servers/gui_input.h"
#include "duality/nodes/tree/idle_frames.h"
#include "duality/nodes/tree/pausing.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/tree/timer.h"
#include "duality/nodes/tree/tween.h"
#include "duality/platform/display_state.h"
#include "tests/check.h"

#include <vector>

using Key = input::Button;

namespace {

struct Counting : Node2D
{
    int runs = 0, presses = 0, releases = 0, helds = 0, taps = 0, languages = 0, lids = 0;
    void process() override
    {
        runs++;
        presses += input::pressed(Key::A);
        releases += input::released(Key::A);
        helds += input::held(Key::A);
        taps += input::gestures().tap;
    }
    void onLidClosed() override { lids++; }
    Coroutine wait(int frames)
    {
        co_await waitFrames(frames);
        waited++;
    }
    Coroutine waitForA()
    {
        co_await waitUntil([] { return input::pressed(Key::A); });
        waited++;
    }
    int waited = 0;
};

// The loop's order (app.cpp), for one tree. State shared by the whole game is put back at the end.
struct Game
{
    SceneTree tree;
    Node2D root;
    ScreenLayout layout;
    input::RawInput raw;

    Game()
    {
        tweens::killAll();
        coroutines::cancelAll();
        idle_frames::reset();
        input::resetActions();
        input::setMuted(false);
        input::update({});
        input::update({});
        pausing::reset();
    }
    ~Game()
    {
        tree.unload();
        input::update({});
        input::update({});
        idle_frames::reset();
        pausing::reset();
    }
    void start() { tree.setRoot(root); }
    // One VBlank; false if it was an idle frame.
    bool frame()
    {
        input::update(raw);
        pausing::beginFrame();
        if (!idle_frames::beginFrame(raw.buttons || raw.touching))
            return false;
        tree.gui().update(tree.root(), layout);
        tree.process();
        tweens::update();
        coroutines::update();
        tree.propagate();
        tree.updateCameras(layout);
        tree.physics().update();
        tree.applyFrees();
        return true;
    }
    void frames(int n)
    {
        for (int i = 0; i < n; i++)
            frame();
    }
    void press(Key k) { raw.buttons |= uint32_t(k); }
    void letGo(Key k) { raw.buttons &= ~uint32_t(k); }
    void tapKey(Key k)
    {
        press(k);
        frame();
        letGo(k);
        frame();
    }
};

} // namespace

TEST(pause_runs_nodes_by_their_process_mode)
{
    Game g;
    Counting plain, menu, menuChild, always, disabled, pausableInMenu;
    menu.setProcessMode(ProcessMode::WhenPaused);
    always.setProcessMode(ProcessMode::Always);
    disabled.setProcessMode(ProcessMode::Disabled);
    pausableInMenu.setProcessMode(ProcessMode::Pausable);
    for (Node *n : {&plain, &menu, &always, &disabled})
        g.root.addChild(*n);
    menu.addChild(menuChild);
    menu.addChild(pausableInMenu);
    g.start();
    CHECK(plain.effectiveProcessMode() == ProcessMode::Pausable);
    CHECK(menuChild.effectiveProcessMode() == ProcessMode::WhenPaused);

    g.frames(3);
    CHECK(plain.runs == 3 && menu.runs == 0 && menuChild.runs == 0 && always.runs == 3 && disabled.runs == 0);
    CHECK(pausableInMenu.runs == 3);
    pausing::setPaused(true);
    CHECK(pausing::paused());
    g.frames(5);
    CHECK(plain.runs == 3 && menu.runs == 5 && menuChild.runs == 5 && always.runs == 8 && disabled.runs == 0);
    CHECK(pausableInMenu.runs == 3);
    pausing::setPaused(false);
    g.frames(2);
    CHECK(plain.runs == 5 && menu.runs == 5 && always.runs == 10);
}

TEST(pause_starts_and_ends_between_frames)
{
    // Asked for in the middle of a process pass, it leaves nodes before and after the asker alike.
    struct Pauser : Node
    {
        bool ask = false;
        void process() override
        {
            if (ask)
                pausing::setPaused(!pausing::paused());
            ask = false;
        }
    };
    Game g;
    Counting before, after;
    Pauser pauser;
    pauser.setProcessMode(ProcessMode::Always);
    for (Node *n : {static_cast<Node *>(&before), static_cast<Node *>(&pauser), static_cast<Node *>(&after)})
        g.root.addChild(*n);
    g.start();
    pauser.ask = true;
    g.frames(4);
    CHECK(before.runs == 1 && after.runs == 1);
    pauser.ask = true;
    g.frames(1);
    CHECK(before.runs == 1 && after.runs == 1);
    g.frames(1);
    CHECK(before.runs == 2 && after.runs == 2);
}

TEST(pause_holds_timers_tweens_and_coroutines_for_its_length)
{
    // The same game with and without a 60-frame pause: the same state, 60 frames later.
    struct World
    {
        Game g;
        Counting walker;
        Timer timer;
        int fired = 0;
        struct Listener : Node
        {
            int *fired = nullptr;
            void onTimeout(Timer &) { (*fired)++; }
        } listener;
        World()
        {
            timer.waitTime = 0.25_fx; // 15 frames
            timer.autostart = true;
            listener.fired = &fired;
            timer.timeout.connect<&Listener::onTimeout>(&listener);
            for (Node *n : {static_cast<Node *>(&walker), static_cast<Node *>(&timer)})
                g.root.addChild(*n);
            g.start();
            walker.createTween().tweenProperty(walker, "position", Vector2{100, 0}, 80);
            g.tree.createTween().tweenProperty(g.root, "position", Vector2{0, 50}, 80);
            walker.wait(30);
        }
    };
    struct State
    {
        int runs, fired, waited;
        fx12 left, x, y;
        bool operator==(const State &) const = default;
    };
    auto stateOf = [](World &w) {
        return State{w.walker.runs, w.fired, w.walker.waited, w.timer.timeLeft(), w.walker.position.x, w.g.root.position.y};
    };
    for (const bool idle : {false, true})
        for (const int at : {7, 29, 30, 44})
        {
            State straight{}, paused{};
            {
                World w;
                idle_frames::setEnabled(idle);
                w.g.frames(50);
                straight = stateOf(w);
            }
            {
                World w;
                idle_frames::setEnabled(idle);
                // A game asks in a frame that runs, never in an idle one: a button is down in both.
                w.g.frames(at - 1);
                w.g.press(Key::B);
                w.g.frame();
                w.g.letGo(Key::B);
                pausing::setPaused(true);
                const State held = stateOf(w);
                w.g.frames(59);
                w.g.press(Key::B);
                w.g.frame();
                w.g.letGo(Key::B);
                CHECK(stateOf(w) == held);
                pausing::setPaused(false);
                w.g.frames(50 - at);
                paused = stateOf(w);
            }
            CHECK(paused == straight);
            CHECK(straight.waited == 1 && straight.fired == 3);
        }
}

TEST(pause_lets_a_signal_wake_a_waiting_coroutine)
{
    struct Asker : Node
    {
        Signal<> *chosen = nullptr;
        bool answered = false;
        Coroutine ask()
        {
            co_await *chosen;
            answered = true;
        }
    };
    Game g;
    Signal<> chosen;
    Asker asker;
    asker.chosen = &chosen;
    g.root.addChild(asker);
    g.start();
    asker.ask();
    pausing::setPaused(true);
    g.frames(2);
    CHECK(!asker.answered);
    chosen.emit();
    CHECK(asker.answered);
}

TEST(pause_lets_idle_frames_pass)
{
    Game g;
    Counting world;
    Timer timer;
    timer.autostart = true;
    g.root.addChild(world);
    g.root.addChild(timer);
    g.start();
    world.createTween().tweenProperty(world, "position", Vector2{100, 0}, 200);
    idle_frames::setEnabled(true);
    g.frames(5);
    pausing::setPaused(true);
    g.frames(3);
    int ran = 0;
    for (int i = 0; i < 100; i++)
        ran += g.frame();
    CHECK(ran == 0); // the tween and the Timer ask for nothing now
    pausing::setPaused(false);
    CHECK(g.frame());
}

TEST(freeze_holds_the_world_and_ends_by_itself)
{
    Game g;
    Counting world, menu, always;
    menu.setProcessMode(ProcessMode::WhenPaused);
    always.setProcessMode(ProcessMode::Always);
    for (Node *n : {&world, &menu, &always})
        g.root.addChild(*n);
    g.start();
    idle_frames::setEnabled(true); // a freeze must wake the loop itself when it ends
    g.frames(1);
    pausing::freezeFor(6);
    pausing::freezeFor(2); // the longer one stands
    const int before = world.runs;
    g.frames(6);
    CHECK(world.runs == before && menu.runs == 0 && !pausing::paused());
    CHECK(g.frame());
    CHECK(world.runs == before + 1);

    // A pause in the middle keeps the rest of it.
    pausing::freezeFor(6);
    g.frames(2);
    pausing::setPaused(true);
    g.frames(20);
    CHECK(pausing::frozenFrames() == 4);
    pausing::setPaused(false);
    g.frames(4);
    CHECK(world.runs == before + 1);
    g.frames(1);
    CHECK(world.runs == before + 2);
}

TEST(slow_motion_runs_one_frame_in_n)
{
    Game g;
    Counting world, always;
    Timer timer;
    timer.waitTime = 0.25_fx; // 15 frames
    timer.oneShot = true;
    timer.autostart = true;
    always.setProcessMode(ProcessMode::Always);
    for (Node *n : {static_cast<Node *>(&world), static_cast<Node *>(&always), static_cast<Node *>(&timer)})
        g.root.addChild(*n);
    g.start();
    idle_frames::setEnabled(true);
    pausing::setSlowMotion(3);
    for (int i = 0; i < 42; i++)
    {
        pausing::setSlowMotion(3); // set every frame, as a script may: the count goes on
        g.frame();
    }
    CHECK(world.runs == 14 && always.runs == 42 && !timer.isStopped());
    g.frames(3);
    CHECK(world.runs == 15 && timer.isStopped());
    pausing::setSlowMotion(1);
    idle_frames::setEnabled(false);
    g.frames(5);
    CHECK(world.runs == 20);
}

TEST(held_nodes_get_the_presses_they_missed_once)
{
    Game g;
    Counting world, always;
    always.setProcessMode(ProcessMode::Always);
    g.root.addChild(world);
    g.root.addChild(always);
    g.start();
    pausing::setSlowMotion(4);
    g.frame(); // runs; the next three don't
    world.waitForA();
    g.tapKey(Key::A); // down and up between two of the world's frames
    CHECK(always.presses == 1 && always.releases == 1 && world.presses == 0);
    g.frames(2);
    CHECK(world.presses == 1 && world.helds == 1 && world.releases == 0 && world.waited == 1);
    g.frames(4);
    CHECK(world.presses == 1 && world.helds == 1 && world.releases == 1);

    // A press on a frame it runs is one press, however long the frames between.
    g.frames(3);
    g.press(Key::A);
    g.frames(8);
    CHECK(world.presses == 2 && world.helds == 3);
    g.letGo(Key::A);
    pausing::setSlowMotion(1);
    g.frames(3);
    CHECK(world.presses == 2 && world.releases == 2 && !input::hasHeldOver());

    // A hit-stop keeps them too.
    pausing::freezeFor(5);
    g.tapKey(Key::A);
    g.frames(4);
    CHECK(world.presses == 3);
    g.frames(3);
    CHECK(world.releases == 3 && !input::hasHeldOver());
}

// In a game several consoles play, input::player(n) keeps them as well.
TEST(held_nodes_get_a_players_presses_they_missed)
{
    struct PlayerCounting : Node2D
    {
        int presses = 0, releases = 0, touches = 0;
        void process() override
        {
            const input::Player &in = input::player(1);
            presses += in.pressed("ui_accept");
            releases += in.released("ui_accept");
            touches += in.touch().pressed;
        }
    };
    Game g;
    PlayerCounting world, always;
    always.setProcessMode(ProcessMode::Always);
    g.root.addChild(world);
    g.root.addChild(always);
    g.start();
    const uint32_t accept = 1u << input::actionIndex("ui_accept");
    const auto frames = [&](int count, uint32_t actions, bool touching) {
        for (int i = 0; i < count; i++)
        {
            input::PlayerInput players[input::MAX_PLAYERS];
            players[1].actions = actions;
            players[1].touching = touching;
            input::setPlayers(players, 0b11);
            g.frame();
        }
    };
    frames(2, 0, false);
    pausing::freezeFor(6);
    frames(2, accept, true);
    frames(4, 0, false);
    CHECK(always.presses == 1 && always.releases == 1 && world.presses == 0);
    frames(4, 0, false);
    CHECK(world.presses == 1 && world.releases == 1 && world.touches == 1 && !input::hasHeldOver());

    pausing::setPaused(true); // a press in the pause is the menu's
    frames(1, 0, false);
    frames(2, accept, false);
    pausing::setPaused(false);
    frames(3, accept, false);
    CHECK(always.presses == 2 && world.presses == 1);
    frames(2, 0, false);
    CHECK(world.releases == 2);
    input::clearPlayers();
}

TEST(held_nodes_see_one_tap_for_a_tap_they_missed)
{
    Game g;
    Counting world;
    g.root.addChild(world);
    g.start();
    pausing::freezeFor(6);
    g.raw.touching = true;
    g.raw.touchX = g.raw.touchY = 50;
    g.frames(3);
    g.raw.touching = false;
    g.frames(3);
    CHECK(world.taps == 0);
    g.frames(4);
    CHECK(world.taps == 1);
}

TEST(presses_made_in_the_pause_stay_there)
{
    Game g;
    Counting world, menu;
    menu.setProcessMode(ProcessMode::WhenPaused);
    g.root.addChild(world);
    g.root.addChild(menu);
    g.start();
    g.frame();
    pausing::setPaused(true);
    g.frame();
    g.tapKey(Key::A);
    // The press that closes the menu, still down when the world goes on.
    g.press(Key::A);
    g.frame();
    CHECK(menu.presses == 2);
    pausing::setPaused(false);
    g.frames(2);
    CHECK(world.presses == 0 && world.helds == 2);
    g.letGo(Key::A);
    g.frames(2);
    CHECK(world.releases == 1);

    // Held from before the pause and let go in it: the world still hears it end.
    g.press(Key::A);
    g.frames(2);
    pausing::setPaused(true);
    g.frames(2);
    g.letGo(Key::A);
    g.frames(2);
    pausing::setPaused(false);
    g.frames(2);
    CHECK(world.presses == 1 && world.releases == 2);
}

TEST(pause_holds_an_areas_signals)
{
    struct Seen : Node
    {
        int entered = 0, exited = 0;
        void in(Area2D &) { entered++; }
        void out(Area2D &) { exited++; }
    };
    Game g;
    Area2D a, b;
    Seen seen;
    for (Area2D *x : {&a, &b})
    {
        x->shape = CollisionShape::Circle;
        x->radius = 8;
        x->layer = x->mask = 1;
        g.root.addChild(*x);
    }
    b.setProcessMode(ProcessMode::Always); // b moves on, a listens
    b.position = {100, 0};
    a.areaEntered.connect<&Seen::in>(&seen);
    a.areaExited.connect<&Seen::out>(&seen);
    g.start();
    g.frame();
    pausing::setPaused(true);
    g.frame();
    b.position = {4, 0};
    g.frames(3);
    CHECK(seen.entered == 0);
    pausing::setPaused(false);
    g.frame();
    CHECK(seen.entered == 1 && seen.exited == 0);
    pausing::setPaused(true);
    g.frame();
    b.position = {100, 0};
    g.frame();
    b.position = {4, 0}; // out and back during the pause: nothing happened
    g.frame();
    pausing::setPaused(false);
    g.frames(2);
    CHECK(seen.entered == 1 && seen.exited == 0);
}

TEST(pause_holds_a_cameras_smoothing)
{
    Game g;
    Camera2D camera;
    camera.positionSmoothingEnabled = true;
    camera.positionSmoothingSpeed = 0.25_fx;
    g.root.addChild(camera);
    g.start();
    g.frame();
    camera.position = {200, 0};
    g.frames(2);
    const Vector2 at = camera.screenCenter();
    pausing::setPaused(true);
    g.frames(10);
    CHECK(camera.screenCenter() == at);
    pausing::setPaused(false);
    g.frame();
    CHECK(camera.screenCenter().x > at.x);
}

TEST(pause_gives_the_buttons_to_the_menu)
{
    struct Presses : Node
    {
        int hud = 0, menu = 0;
        void onHud() { hud++; }
        void onMenu() { menu++; }
    };
    Game g;
    Button hud, resume;
    Node2D menu; // no focus scope: the d-pad still finds its way in
    Presses presses;
    for (Button *b : {&hud, &resume})
        b->size = {60, 16};
    hud.position = {60, 256 + 40};
    resume.position = {60, 256 + 100};
    menu.setProcessMode(ProcessMode::WhenPaused);
    g.root.addChild(hud);
    g.root.addChild(menu);
    menu.addChild(resume);
    hud.pressed.connect<&Presses::onHud>(&presses);
    resume.pressed.connect<&Presses::onMenu>(&presses);
    g.start();
    g.frame();
    hud.grabFocus();
    g.tapKey(Key::Down); // the menu isn't running: not a neighbour
    CHECK(hud.hasFocus());
    g.tapKey(Key::A);
    CHECK(presses.hud == 1);

    pausing::setPaused(true);
    g.frame();
    g.tapKey(Key::A);
    CHECK(presses.hud == 1);
    auto tapAt = [&](int x, int y) {
        g.raw.touching = true;
        g.raw.touchX = x;
        g.raw.touchY = y;
        g.frames(2);
        g.raw.touching = false;
        g.frame();
    };
    tapAt(60, 40);
    CHECK(presses.hud == 1);
    g.tapKey(Key::Down);
    CHECK(resume.hasFocus());
    g.tapKey(Key::A);
    tapAt(60, 100);
    CHECK(presses.menu == 2);
    pausing::setPaused(false);
    g.frame();
    tapAt(60, 100);
    CHECK(presses.menu == 2);

    // A tap that falls on frames slow motion skips still presses.
    pausing::setSlowMotion(8);
    g.frame();
    tapAt(60, 40);
    CHECK(presses.hud == 2);
}

TEST(lid_reaches_paused_nodes)
{
    Game g;
    Counting world;
    g.root.addChild(world);
    g.start();
    pausing::setPaused(true);
    g.frame();
    g.tree.notifyLid(true);
    CHECK(world.lids == 1);
}
