# Timing and animation

A script's `process()` runs about 60 times a second and has to be done each time in a fraction of a frame. Most of
what happens in a game takes longer than that. A door slides open in half a second, a bomb goes off after three, and
a guard walks, stops, turns round and walks back. You could count frames for each of these in `process()`, and with a
few of them going at once, the counters and flags soon take more room than the game.

duality has five helpers that do the counting:

| For | Use |
|---|---|
| moving or fading something from here to there | a [tween](#moving-something-with-a-tween) |
| something that happens after a while, or again and again | a [Timer](#a-timer) |
| a sequence of steps, each waiting for the last | a [coroutine](#steps-in-order-with-a-coroutine) |
| a movement you want to shape by eye in the editor | a [keyframe animation](#a-keyframe-animation) |
| a character that does one thing at a time and switches | a [state machine](#one-state-at-a-time) |

## Moving something with a tween

A **tween** changes a node's property bit by bit over a number of frames. This one opens a door by sliding it up 32
pixels in half a second, waits, and then calls a function:

```{code-block} cpp
:caption: source/gate.h

void openDoor()
{
    Tween &t = createTween();
    t.tweenProperty(*door, "position", door->position + Vector2{0, -32}, 30)
        .setTrans(Trans::Quad);
    t.tweenInterval(20);
    t.tweenCallback<&Gate::doorOpened>(this);
}
```

You call `openDoor()` once, and the tween does the rest on its own. (Calling it from `process()` on every frame would
start a new tween each time.) The steps run one after another, each for its number of frames. Put `t.parallel()`
before a step to run it together with the one above it.

A tween can change most properties that the Inspector shows as numbers, positions, colours or ticks. You name the
property in quotation marks, and a wrong name stops the game with a message.

`setTrans` chooses the shape of the movement. `Linear`, the default, goes at one speed, which looks mechanical.
`Sine`, `Quad` and `Cubic` start and stop more gently, in that order. `Back` goes a little too far and returns,
`Bounce` drops like a ball, and `Elastic` wobbles. `setEase` says at which end this happens: `In` for the start, `Out`
for the end, `InOut` for both.

A tween can also repeat. This makes a "Press A" label blink for as long as its scene lasts:

```{code-block} cpp
:caption: source/gate.h

Tween &blink = createTween().setLoops();
blink.tweenProperty(*prompt, "visible", false, 20);
blink.tweenProperty(*prompt, "visible", true, 20);
```

`setLoops(3)` would do it three times.

## A Timer

A {doc}`Timer <../reference/timer>` is a node that sends the signal `timeout` when its `waitTime` is over. It repeats
until you stop it, or goes off once with `oneShot` on. With `autostart` on, it begins as the scene starts. That's all
you need for a new enemy every two seconds, and Falling Catch [drops its crockery](../tutorial/falling.md#dropping-them)
this way at first.

A script can also look at a Timer. Give a weapon a one-shot Timer called `Cooldown`, and the weapon can't fire again
until it has run out:

```{code-block} cpp
:caption: source/cannon.h

void fire()
{
    if (!cooldown->isStopped())
        return;
    shots++;
    cooldown->start();
}
```

`timeLeft()` gives the seconds that remain, for a countdown on the screen.

## Steps in order with a coroutine

A meeting in a story goes step by step. Someone speaks, a second passes, they walk over, they speak again, and then the
game waits for the player. With signals alone, each step would need a function that starts the next one. A
**coroutine** is one function that can wait in the middle:

```{code-block} cpp
:caption: source/meeting.h

Coroutine meeting()
{
    line->setText("Who's there?");
    co_await waitSeconds(1);
    Tween &step = createTween();
    step.tweenProperty(*guard, "position", Vector2{100, 80}, 40);
    co_await step.finished;
    line->setText("Oh, it's you.");
    co_await waitUntil([] { return input::pressed("talk"); });
    line->setText("");
}
```

The function returns `Coroutine`, and that lets it use `co_await`. At each `co_await` it pauses, the game carries on,
and when the wait is over the function goes on from the same line. You start it with an ordinary call, `meeting();`.

You can wait for:

- a time: `waitSeconds(1)` or `waitFrames(30)`
- a signal: `co_await step.finished`, or a button's `pressed`
- a condition: `waitUntil(...)` checks it every frame. The `[] { ... }` is a small function written on the spot (a
  lambda). Write `[this]` if it uses your script's own fields.
- another coroutine: `co_await enemyTurn()`

The `duel` scene in `examples/showcase` is a whole battle written like this, with a coroutine for each turn:

![A hero and a slime under a night sky, a 12 rising over the slime, and the line "The hero attacks!"](media/duel-turn.png){.ds-screens}

When a node leaves the scene, its coroutines and tweens stop with it, so a cutscene can't go on after its actors have
gone.

## A keyframe animation

Some movements are easier to draw than to write. In a **keyframe animation** you say where things are at certain
moments, and duality fills in the frames between. The `curtain` scene in `examples/showcase` opens on two panels that
part, plays a chime and drops in a title, without a script:

![Two dark panels sliding apart in front of a night sky with a moon](media/curtain-opening.png){.ds-screens}

To make one of your own:

1. Add an {doc}`AnimationPlayer <../reference/animationplayer>` beside the nodes it should move. It can't be the
   scene's root.
2. Open the Animation tab at the bottom of the editor. With the player selected, it asks for the name of a new file.
   Type one and press Make it.
3. Press New to add an animation, and set how long it lasts.
4. Press + Track, and pick a node and one of its properties. The track's first key goes where the playhead is, with
   the value the scene has now.
5. Right-click further along the track's row and choose Add a key at. The new key is selected, and you change its
   value and the curve to the next key in the panel. The curves are the same shapes as a tween's.
6. Press Play in the panel to see it in the canvas. The scene itself isn't changed.

A track can call a function in place of changing a property. The curtain's chime is the function `play` of an
{doc}`AudioStreamPlayer <../reference/audiostreamplayer>`. Calls like that happen only in the game, not in the
editor's preview.

Set the player's `autoplay` to the animation's name to start it with the scene, or start it from a script with
`player->play("Open")`. A coroutine can wait for it with `co_await player->animationFinished`.

The same node plays the animations of 3D models, which come from Blender. Lantern Courtyard shows
[how](../tutorial-3d/walking.md#the-model-and-its-animations).

## One state at a time

A guard stands at a post. When the player comes near, it gives chase, and when the player gets away, it walks back.
At any moment it does exactly one of those things. If you keep track with a few true-or-false fields, sooner or later
two of them are true together. A **state machine** holds one state out of a list that you write down:

```{code-block} cpp
:caption: examples/showcase/source/chase.h, shortened

enum class EnemyState
{
    Guard,
    Chase,
    Return,
};

class ChaseEnemy : public CharacterBody2D
{
    DL_NODE(ChaseEnemy, CharacterBody2D)

public:
    /// What it is doing.
    StateMachine<ChaseEnemy, EnemyState> brain;

    void process() override { brain.process(*this); }

private:
    void guardProcess()
    {
        if (heroDistance() < sightRange)
            brain.change(EnemyState::Chase);
    }
    void chaseEnter() { agent->targetNode = hero; }
    void chaseProcess()
    {
        if (heroDistance() > giveUpRange)
            brain.change(EnemyState::Return);
    }
    // ... and the same for Return
};
```

You never say which function belongs to which state, because duality goes by the names. For the state `Chase`,
`chaseEnter()` runs once when it begins, `chaseProcess()` on every frame while it lasts, and `chaseExit()` once when it
ends. Leave out the ones you don't need. If a name is nearly right, such as `chaseUpdate`, the build stops and tells
you what it expected.

![Three red enemies in a maze seen from above, two of them bright and one dimmed at its post, with the yellow player between the walls](media/chase-states.png){.ds-screens}

In the `chase` scene the enemies that have seen the player are bright, and one that is still on guard is dimmed. The
state is also in the Inspector, where you choose the one an enemy starts in. While the game runs on the PC, select an
enemy in the Remote tree to watch its state change.

A menu that opens over another needs to remember where it came from. For that, a state machine can keep a stack of
states, with `push()` and `pop()`. The `camp` scene from [Menus and touch](menus-and-touch.md#a-window-over-a-window)
works like this.

## When the game is paused

All five wait while their node is paused. {doc}`Pausing <../reference/pausing>` explains how to stop the game while a
menu runs, how to hold it still for a few frames when a hit lands, and how to slow it down.

## Limits

These helpers take their memory from fixed amounts that are set aside when the game starts. By default a game can have
32 tweens running at once with 128 steps between them, and 8 coroutines. Going past a limit stops the game with a
message that names it. Project settings, on the Engine limits tab, has the numbers.

How each of them works inside is on the internals page {doc}`Gameplay helpers <../internals/gameplay-helpers>`.

## Try it

In `examples/showcase`, `run pc duel` plays the battle (A moves the text on), `run pc curtain` the animation, and
`run pc chase` the guards. Open `curtain` in the editor too, select its `Intro` node, and drag the playhead in the
Animation tab to see the curtain open and close.
