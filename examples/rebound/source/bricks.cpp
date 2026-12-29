// Bricks: duality's physics test game (phase 12; docs/learning/physics.html).
//
//   Ball     a CharacterBody2D: moveAndCollide, then bounce off what it hit
//            (velocity.bounce(normal)); off the paddle, the angle depends on where
//            it landed. Before a launch, a RayCast2D shows where it would go.
//   Paddle   a CharacterBody2D moved with moveAndCollide, so the walls stop it.
//   Brick    a StaticBody2D, instanced by a ScenePool; freed when the ball hits it.
//   Walls    StaticBody2Ds in the scene file.
//
// The field spans both screens: bricks on the top one, the paddle on the bottom.

#include <cstdint>
#include <iterator> // std::size

#include "duality/app.h"
#include "duality/core/color.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/2d/physics/physics_body2d.h"
#include "duality/nodes/2d/physics/ray_cast2d.h"
#include "duality/nodes/2d/physics/static_body2d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/object/signal.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_pool.h"
#include "duality/nodes/tree/transition.h"
#include "duality/render/textures/texture.h"

constexpr int WORLD_BOTTOM = 448; // the bottom screen's lower edge
constexpr int COLUMNS = 14, ROWS = 5;

// ---------------------------------------------------------------------------
// Palette and textures (procedural: drawn at start-up)
// ---------------------------------------------------------------------------

enum Colour : uint8_t { CLEAR, WHITE, WOOD, WOOD_DARK, DOT, BRICK = 5 }; // BRICK + 2 * row (+1: its shade)

const uint16_t PALETTE[] = {
    rgb15(31, 31, 31), rgb15(26, 19, 10), rgb15(17, 11, 5), rgb15(20, 24, 31), // white, wood, dark wood, dot
    rgb15(29, 8, 8),   rgb15(20, 4, 4),                                         // red
    rgb15(31, 18, 6),  rgb15(22, 11, 2),                                        // orange
    rgb15(29, 27, 8),  rgb15(20, 18, 3),                                        // yellow
    rgb15(9, 24, 10),  rgb15(4, 16, 5),                                         // green
    rgb15(9, 16, 30),  rgb15(4, 9, 21),                                         // blue
};

template <int Row>
void drawBrick(Canvas &c) // 16x8, a 1-pixel gap right and below, a darker lower edge
{
    for (int y = 0; y < 7; y++)
        for (int x = 0; x < 15; x++)
            c.set(x, y, uint8_t(BRICK + 2 * Row + (y >= 5 ? 1 : 0)));
}

void drawBall(Canvas &c) // a disc of diameter 7 in 8x8
{
    for (int y = 0; y < 7; y++)
        for (int x = 0; x < 7; x++)
            if ((2 * x - 6) * (2 * x - 6) + (2 * y - 6) * (2 * y - 6) <= 7 * 7)
                c.set(x + 1, y + 1, WHITE);
}

void drawPaddle(Canvas &c) // 32x8: the shape is 32x6
{
    for (int y = 1; y < 7; y++)
        for (int x = 0; x < 32; x++)
            c.set(x, y, (x < 2 || x > 29 || y == 6) ? WOOD_DARK : WOOD);
}

void drawDot(Canvas &c) // a 2x2 dot in 8x8
{
    for (int y = 3; y < 5; y++)
        for (int x = 3; x < 5; x++)
            c.set(x, y, DOT);
}

Texture brickTextures[ROWS] = {
    Texture::procedural("brick0", 16, 8, drawBrick<0>), Texture::procedural("brick1", 16, 8, drawBrick<1>),
    Texture::procedural("brick2", 16, 8, drawBrick<2>), Texture::procedural("brick3", 16, 8, drawBrick<3>),
    Texture::procedural("brick4", 16, 8, drawBrick<4>),
};
Texture ballTexture = Texture::procedural("ball", 8, 8, drawBall);
Texture paddleTexture = Texture::procedural("paddle", 32, 8, drawPaddle);
Texture dotTexture = Texture::procedural("dot", 8, 8, drawDot);

// ---------------------------------------------------------------------------
// Brick
// ---------------------------------------------------------------------------

class Brick : public StaticBody2D
{
    DL_NODE(Brick, StaticBody2D)

public:
    NodeRef<Sprite2D> sprite;
};

DL_TYPE(Brick, DL_FIELD(sprite));

// ---------------------------------------------------------------------------
// Paddle: follows the stylus, or Left/Right; the walls stop it
// ---------------------------------------------------------------------------

class Paddle : public CharacterBody2D
{
    DL_NODE(Paddle, CharacterBody2D)

public:
    fx12 speed = 4; // pixels per frame with the D-pad

    void process() override
    {
        fx12 dx = 0;
        const input::Touch &touch = input::touch();
        if (touch.held && touch.y > 120) // the lower part of the screen steers
            dx = fx12(touch.x) - position.x;
        if (input::held("move_left"))
            dx -= speed;
        if (input::held("move_right"))
            dx += speed;
        if (dx != 0)
            moveAndCollide({dx, 0});
    }
};

DL_TYPE(Paddle, DL_FIELD(speed));

// ---------------------------------------------------------------------------
// Ball: waits on the paddle (aiming), then flies and bounces
// ---------------------------------------------------------------------------

class Ball : public CharacterBody2D
{
    DL_NODE(Ball, CharacterBody2D)

public:
    NodeRef<Paddle> paddle;
    NodeRef<RayCast2D> aim;
    NodeRef<Node2D> dots;
    fx12 speed = 2.5_fx; // pixels per frame

    Signal<Brick &> brickHit;
    Signal<> lost;

    bool waiting() const { return waiting_; }
    void wait() // back onto the paddle
    {
        waiting_ = true;
        angle_ = 1024; // a little right of straight up
    }
    void faster() { speed = speed < 5 ? speed + 0.05_fx : speed; }

    void process() override
    {
        if (waiting_)
            return aimAndWait();

        // The motion of one frame; after a bounce, the rest of it in the new direction.
        Vector2 motion = velocity;
        for (int bounces = 0; bounces < 3 && motion != Vector2{}; bounces++)
        {
            const KinematicCollision2D c = moveAndCollide(motion);
            if (!c)
                break;
            if (c.collider == paddle.get() && c.normal.y < 0)
                velocity = offPaddle(); // the angle depends on where it landed
            else
                velocity = velocity.bounce(c.normal);
            motion = velocity * (c.remainder.length() / speed);
            if (Brick *b = c.collider->as<Brick>(); b && !b->isQueuedForFree())
                brickHit.emit(*b);
        }
        if (position.y > WORLD_BOTTOM + 8)
            lost.emit();
    }

private:
    bool waiting_ = true;
    int angle_ = 1024; // binary radians (32768 = full turn) from straight up; clockwise

    static Vector2 direction(int angle) { return Vector2{0, -1}.rotated(angle); }

    // Off the paddle: straight up at its middle, up to 60 degrees at its ends.
    Vector2 offPaddle() const
    {
        fx12 offset = (position.x - paddle->position.x) / paddle->halfSize.x; // -1..1
        offset = offset < -1 ? fx12(-1) : offset > 1 ? fx12(1) : offset;
        return direction((offset * 5461).toInt()) * speed; // 5461 = 60 degrees
    }

    void aimAndWait()
    {
        // Sit on the paddle; L / R turn the aim (between 70 degrees left and right).
        position = {paddle->position.x, paddle->position.y - paddle->halfSize.y - radius - 1};
        if (input::held("aim_left"))
            angle_ -= 128;
        if (input::held("aim_right"))
            angle_ += 128;
        angle_ = angle_ < -6372 ? -6372 : angle_ > 6372 ? 6372 : angle_; // 6372 = 70 degrees
        const Vector2 dir = direction(angle_);

        // The ray: from the ball to 450 px ahead; the dots run to what it hits.
        aim->targetPosition = dir * 450;
        aim->forceRaycastUpdate();
        const Vector2 end = aim->isColliding() ? aim->collisionPoint() - position : dir * 450;
        int i = 0, count = 0;
        for ([[maybe_unused]] Node &n : dots->children())
            count++;
        for (Node &n : dots->children())
            if (Node2D *dot = n.as<Node2D>())
                dot->position = end * fx12(++i) / count; // the last one on the hit point

        if (input::pressed("launch") || (input::touch().pressed && input::touch().y < 120))
        {
            waiting_ = false;
            velocity = dir * speed;
            dots->visible = false;
        }
        else
            dots->visible = true;
    }
};

DL_TYPE(Ball, DL_FIELD(paddle), DL_FIELD(aim), DL_FIELD(dots), DL_FIELD(speed), DL_SIGNAL(brickHit),
        DL_SIGNAL(lost));

// ---------------------------------------------------------------------------
// Bricks: the game (the scene's root)
// ---------------------------------------------------------------------------

class Bricks : public Node2D
{
    DL_NODE(Bricks, Node2D)

public:
    const SceneData *brickScene = nullptr;
    NodeRef<Node2D> bricks;
    NodeRef<Ball> ball;
    NodeRef<Paddle> paddle;
    NodeRef<Label> scoreLabel, livesLabel, message;
    int lives = 3;

    void ready() override
    {
        render::setPalette(1, PALETTE, int(std::size(PALETTE)));
        render::setBackdrop(rgb15(3, 4, 8));
        pool_.init(*this, *brickScene, COLUMNS * ROWS);
        ball->brickHit.connect<&Bricks::onBrickHit>(this);
        ball->lost.connect<&Bricks::onLost>(this);
        build();
        ball->wait();
        showHud();
    }

    void process() override
    {
        if (over_)
        {
            if (input::pressed("restart") || input::touch().pressed)
                tree()->changeScene(*tree()->currentScene(), Transition::fade(20));
            return;
        }
        if (cleared_ && pool_.active() == 0) // the last brick went at the end of last frame
        {
            cleared_ = false;
            build();
            ball->wait();
        }
        message->setText(ball->waiting() ? "L/R: aim    A or tap above: launch" : "");
    }

    void onBrickHit(Brick &b)
    {
        b.queueFree();
        score_++;
        ball->faster();
        if (pool_.active() == 1) // this one is freed at the end of the frame: a new wall next frame
            cleared_ = true;
        showHud();
    }

    void onLost()
    {
        lives--;
        showHud();
        if (lives <= 0)
        {
            over_ = true;
            ball->velocity = {};
            ball->visible = false;
            message->setText("Game over: Start or tap to play again");
            return;
        }
        ball->wait();
    }

private:
    void build() // the wall of bricks, row by row (top screen)
    {
        for (int r = 0; r < ROWS; r++)
            for (int c = 0; c < COLUMNS; c++)
            {
                Brick *b = pool_.spawn(*bricks);
                b->position = {24 + 16 * c, 36 + 10 * r};
                b->sprite->setTexture(&brickTextures[r]);
            }
    }

    void showHud()
    {
        scoreLabel->format("Score %d", score_);
        livesLabel->format("Balls %d", lives < 0 ? 0 : lives);
    }

    ScenePool<Brick> pool_;
    int score_ = 0;
    bool over_ = false, cleared_ = false;
};

DL_TYPE(Bricks, DL_FIELD(brickScene), DL_FIELD(bricks), DL_FIELD(ball), DL_FIELD(paddle), DL_FIELD(scoreLabel),
        DL_FIELD(livesLabel), DL_FIELD(message), DL_FIELD(lives));
