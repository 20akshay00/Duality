// Catcher: duality's first game (phase 4; design in docs/learning/spawning-signals-collision.html).
//
// Fruit spawns at a random x above the top screen and falls through the gap onto
// the bottom screen; the paddle catches it. A catch scores; a miss costs a life;
// with no lives left the game is over, and Start (or a tap) plays again, B goes
// back to the title (source/menus.cpp). Every 5 catches, fruit comes more often
// and falls faster.
//
// What it uses from the engine (phase 4):
//   ScenePool    fruit instances of scenes/fruit.scene.json, freed with queueFree()
//   Signals      a fruit's `caught` and `missed`, connected by the game when it
//                spawns one; the fruit's own areaEntered -> onTouch is in the scene file
//   Area2D       fruit (layer 2, detects layer 1) and paddle (layer 1)
//   Random       spawn positions and speeds
//   Label        score, best, lives and the game-over lines (phase 5, docs/learning/text.html)
//   Sound        AudioStreamPlayer nodes for the music and the game-over jingle (in the
//                scene file); audio::play for catch and miss (phase 7, docs/learning/sound.html;
//                the files are in sounds/, CC0)
//   Engine fx    at game over, both screens dim over a third of a second while the
//                text stays bright (phase 8, docs/learning/transitions.html); a restart
//                resets them, like every scene change
//   Timer        SpawnTimer drops a fruit each timeout; each level shortens its wait
//   Tweens       the dim (a method tween) and the game-over lines dropping in with a
//                bounce (a property tween), in parallel
//   Transitions  the restart fades to black and back (Start) or pixelates (a tap);
//                the music fades with it and, the new game asking for the same
//                song, turns around. The title irises in; B fades back to it.
//   Save data    the best score and the number of games (source/progress.h) are
//                loaded by the title screen and stored at each game over (phase 9)
//   Actions      input.json names what the buttons do (move_left, restart, ...);
//                the menus use the built-in ui_* actions (step 8e)
//
//   scenes/title.scene.json     the title screen (Title, menus.cpp): the start scene
//   scenes/credits.scene.json   the credits (Credits, menus.cpp)
//   scenes/catcher.scene.json   the level: Game (Catcher), a "Fruits" container, the paddle
//   scenes/fruit.scene.json     one fruit: Fruit (an Area2D) + Sprite2D
//
// World space: top screen y in [0, 192), gap, bottom screen y in [256, 448).
// Controls: stylus or Left/Right (Y/A) move the paddle; after a game over, Start
// or a tap plays again and B goes to the title; Select shows engine statistics
// (debug text, over the game).

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <iterator> // std::size

#include "duality/app.h"
#include "duality/audio/audio.h"
#include "duality/core/color.h"
#include "duality/core/debug.h"
#include "duality/core/input/input.h"
#include "duality/core/random.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/effects/screen_environment.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/audio/audio_stream_player.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/object/signal.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_pool.h"
#include "duality/nodes/tree/timer.h"
#include "duality/nodes/tree/tween.h"
#include "duality/render/textures/texture.h"

#include "source/look.h"
#include "source/progress.h"

constexpr int WORLD_BOTTOM = 448; // bottom edge of the bottom screen

// ---------------------------------------------------------------------------
// Palette and textures
// ---------------------------------------------------------------------------

enum Colour : uint8_t { CLEAR = 0, RED = 1, SHINE = 2, LEAF = 3, STEM = 4, WOOD = 5, WOOD_DARK = 6 };

const uint16_t PALETTE[] = {
    rgb15(27, 5, 6),   // RED
    rgb15(31, 22, 22), // SHINE
    rgb15(8, 24, 8),   // LEAF
    rgb15(14, 9, 4),   // STEM
    rgb15(26, 19, 10), // WOOD
    rgb15(17, 11, 5),  // WOOD_DARK
};

// An apple: a disc with a highlight, a stem and a leaf (16x16).
void drawFruit(Canvas &c)
{
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
        {
            int dx = 2 * x - 15, dy = 2 * y - 19; // doubled distances from (7.5, 9.5)
            if (dx * dx + dy * dy <= 12 * 12)
                c.set(x, y, (x == 5 && (y == 6 || y == 7)) || (x == 6 && y == 6) ? SHINE : RED);
        }
    c.set(8, 2, STEM);
    c.set(8, 3, STEM);
    for (int x = 9; x < 12; x++)
        c.set(x, 2, LEAF);
    c.set(10, 1, LEAF);
}

// A wooden bar with darker ends (32x8).
void drawPaddle(Canvas &c)
{
    for (int y = 1; y < 7; y++)
        for (int x = 0; x < 32; x++)
            c.set(x, y, (x < 2 || x > 29 || y == 6) ? WOOD_DARK : WOOD);
}

Texture fruitTexture = Texture::procedural("fruit", 16, 16, drawFruit);
Texture paddleTexture = Texture::procedural("paddle", 32, 8, drawPaddle);

Progress progress;

void setCatcherLook()
{
    render::setPalette(1, PALETTE, int(std::size(PALETTE))); // entries 1.. (0 is transparent)
    render::setBackdrop(rgb15(4, 8, 14));
}

// ---------------------------------------------------------------------------
// Fruit: falls, and frees itself below the bottom screen
// ---------------------------------------------------------------------------

class Fruit : public Area2D
{
    DL_NODE(Fruit, Area2D)

public:
    fx12 speed = 1.5_fx; // pixels per frame
    Signal<Fruit &> missed; // fell off the bottom
    Signal<Fruit &> caught; // touched the paddle

    // Connected to this fruit's own areaEntered in fruit.scene.json. The mask
    // (1, the paddle's layer) means only the paddle is reported.
    void onTouch(Area2D &)
    {
        if (isQueuedForFree())
            return; // already caught or missed this frame
        caught.emit(*this);
        queueFree();
    }

    void process() override
    {
        position.y += speed;
        if (position.y > WORLD_BOTTOM + 16)
        {
            missed.emit(*this);
            queueFree(); // the pool's slot is free at the end of this frame; destroying
                         // the fruit then removes its connections
        }
    }
};

DL_TYPE(Fruit, DL_FIELD(speed), DL_SIGNAL(missed), DL_SIGNAL(caught), DL_METHOD(onTouch));

// ---------------------------------------------------------------------------
// Paddle: follows the stylus, or Left/Right
// ---------------------------------------------------------------------------

class Paddle : public Area2D
{
    DL_NODE(Paddle, Area2D)

public:
    fx12 speed = 3; // pixels per frame with the D-pad

    void process() override
    {
        const input::Touch &touch = input::touch();
        if (touch.held)
            position.x = touch.x;
        if (input::held("move_left"))
            position.x -= speed;
        if (input::held("move_right"))
            position.x += speed;
        fx12 half = halfSize.x;
        position.x = position.x < half ? half : position.x > 256 - half ? 256 - half : position.x;
    }
};

DL_TYPE(Paddle, DL_FIELD(speed));

// ---------------------------------------------------------------------------
// Catcher: the game (the scene's root)
// ---------------------------------------------------------------------------

class Catcher : public Node2D
{
    DL_NODE(Catcher, Node2D)

public:
    const SceneData *fruitScene = nullptr; // "fruitScene": "fruit"
    int maxFruits = 12;
    int lives = 3;
    NodeRef<Node2D> fruits; // where fruit instances go
    NodeRef<Timer> spawnTimer; // a fruit each timeout; its waitTime at the start is level 0's
    NodeRef<Label> scoreLabel, bestLabel, livesLabel;
    NodeRef<Node2D> gameOver; // hidden until the game ends; holds the game-over lines
    NodeRef<Label> result;    // "You caught 7", in gameOver
    NodeRef<AudioStreamPlayer> music, gameOverJingle;
    NodeRef<ScreenEnvironment> look; // its fade dims the playfield at game over

    void ready() override;
    void process() override;

    void onMissed(Fruit &fruit);
    void onCaught(Fruit &fruit);
    void onSpawnTimer(Timer &timer);

private:
    Fruit *spawn();
    int level() const { return score_ / 5; } // difficulty: +1 every 5 catches
    void showHud();
    void showStats();

    ScenePool<Fruit> pool_;
    Random rng_;
    bool seeded_ = false;
    bool over_ = false;
    bool stats_ = false;
    fx12 firstWait_ = 0; // spawnTimer's waitTime at the start, in seconds
    int score_ = 0;
    int textPeak_ = 0; // most microseconds spent on labels in one frame (statistics)
    static constexpr int DIM_LEVEL = 10, DIM_FRAMES = 20;
};

DL_TYPE(Catcher,
        DL_FIELD(fruitScene),
        DL_FIELD(maxFruits),
        DL_FIELD(lives),
        DL_FIELD(fruits),
        DL_FIELD(spawnTimer),
        DL_FIELD(scoreLabel),
        DL_FIELD(bestLabel),
        DL_FIELD(livesLabel),
        DL_FIELD(gameOver),
        DL_FIELD(result),
        DL_FIELD(music),
        DL_FIELD(gameOverJingle),
        DL_FIELD(look),
        DL_METHOD(onMissed),
        DL_METHOD(onCaught));

namespace {

// One whole debug text row (32 columns), padded with spaces so it overwrites what
// was there: the debug text layer keeps its contents across frames and scenes.
void line(int row, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void line(int row, const char *fmt, ...)
{
    char text[33];
    va_list args;
    va_start(args, fmt);
    int n = std::vsnprintf(text, sizeof text, fmt, args);
    va_end(args);
    for (int i = n < 0 ? 0 : n; i < 32; i++)
        text[i] = ' ';
    text[32] = '\0';
    debug::printAt(row, 0, "%s", text);
}

void clearRow(int row) { line(row, "%s", ""); }

} // namespace

void Catcher::ready()
{
    setCatcherLook();
    pool_.init(*this, *fruitScene, maxFruits);
    firstWait_ = spawnTimer->waitTime;
    spawnTimer->timeout.connect<&Catcher::onSpawnTimer>(this);

    for (int row = 2; row < 8; row++) // a restart: clear the last game's statistics
        clearRow(row);
    showHud();
}

Fruit *Catcher::spawn()
{
    // Faster with each level, up to a limit the paddle can still follow.
    fx12 lo = 0.75_fx + fx12(level()) / 8, hi = 2.5_fx + fx12(level()) / 5;
    Fruit *f = pool_.spawn(*fruits);
    f->position = {rng_.range(16, 240), -16};
    f->speed = rng_.fx(lo < 2 ? lo : 2_fx, hi < 4 ? hi : 4_fx);
    f->missed.connect<&Catcher::onMissed>(this); // from an instance to the level: made in code
    f->caught.connect<&Catcher::onCaught>(this);
    return f;
}

void Catcher::process()
{
    // Each game differs: seed from the frame count at the first input.
    if (!seeded_ && (input::touch().pressed || input::pressed("move_left") || input::pressed("move_right")))
    {
        rng_.reseed(app::frameCount());
        seeded_ = true;
    }

    if (input::pressed("stats"))
    {
        stats_ = !stats_;
        for (int row = 2; row < 8; row++)
            clearRow(row);
        textPeak_ = 0;
    }
    if (stats_)
        showStats();
    else
        textPeak_ = 0;

    if (over_)
    {
        const SceneData &again = *tree()->currentScene(); // a fresh game, once the screen is covered
        if (input::pressed("restart"))
            tree()->changeScene(again, Transition::fade(20));
        else if (input::touch().pressed)
            tree()->changeScene(again, Transition::mosaic(30).in(20));
        else if (input::pressed("to_title"))
            tree()->changeScene("title", Transition::fade(30));
        return;
    }
}

void Catcher::onSpawnTimer(Timer &timer)
{
    if (pool_.active() < pool_.capacity())
        spawn();
    const fx12 wait = firstWait_ - 0.05_fx * level(); // 3 frames sooner each level
    timer.waitTime = wait < 0.2_fx ? 0.2_fx : wait;   // from the next wait on
}

void Catcher::onMissed(Fruit &)
{
    if (over_)
        return; // fruit still falling after the end costs nothing
    lives--;
    if (lives <= 0)
    {
        over_ = true;
        spawnTimer->stop();
        progress.games++;
        save::store(progress); // the screen is about to dim: a short stall goes unseen
        result->format(score_ == progress.best && score_ > 0 ? "You caught %d: a new best!" : "You caught %d", score_);
        gameOver->visible = true;
        // The playfield darkens (labels aren't dimmed: Layers::Game) while the lines
        // drop in from higher up and bounce into place.
        const Vector2 place = gameOver->position;
        gameOver->position.y -= 48;
        Tween &t = createTween().setParallel();
        t.tweenProperty(*look, "fade", -DIM_LEVEL, DIM_FRAMES);
        t.tweenProperty(*gameOver, "position", place, 45).setTrans(Trans::Bounce).setEase(Ease::Out);
        music->stop(); // fades away (its `fade`) under the jingle
        gameOverJingle->play();
    }
    else
        audio::play("fruit/miss");
    showHud();
}

void Catcher::onCaught(Fruit &)
{
    if (over_)
        return;
    score_++;
    if (score_ > progress.best)
        progress.best = score_;
    audio::play("fruit/catch");
    showHud();
}

// Labels redraw only when their text changes, so this can run on every event.
void Catcher::showHud()
{
    scoreLabel->format("Score %d", score_);
    bestLabel->format("Best %d", progress.best);
    livesLabel->format("Lives %d", lives < 0 ? 0 : lives);
}

void Catcher::showStats()
{
    line(2, " fruit %2d/%2d  slot %u B", pool_.active(), pool_.capacity(), unsigned(pool_.slotBytes()));
    line(3, " scene memory %u B", unsigned(tree()->sceneMemory().used()));
    line(4, " connections %d  overlaps %d", signals::connectionsUsed(), tree()->physics().overlapCount());
    line(5, " cpu %d%%  level %d", app::cpuPercent(), level());
    const RenderStats &r = app::renderStats();
    if (r.textMicros > textPeak_)
        textPeak_ = r.textMicros;
    line(6, " labels %d  redrawn %d", r.labels, r.labelsRedrawn);
    line(7, " text %3d us  peak %3d us", r.textMicros, textPeak_);
}
