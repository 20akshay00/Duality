// The wizard (scenes/play.scene.json): walks with the D-pad relative to the camera (source/camera_rig.h),
// slower while it casts (its upper body casting on a second, masked AnimationPlayer while the legs walk),
// easing its speed and turning to face its way; B jumps (higher the longer it's held, still allowed a
// moment after walking off an edge or pressed just before landing); A casts fire from the staff (a wind-up
// queued into the held cast; the fire starts at the wind-up's "Fire" marker), which burns brambles in front of it (source/bramble.h). Feedback: dust at its feet
// while it runs and a puff and a squash where it lands, a stretch as it takes off, and sounds for its
// steps (as each foot comes down in the walk, which plays at the speed it moves), jumps, landings and the
// spell (sounds/make_sounds.py). Movement is the walking demo's
// (examples/features_3d, walking_player.h): moveAndSlide over the clearing's collision mesh. Copied from examples/hilltop (3D-20 R1).

#pragma once

#include "bramble.h"

#include "duality/audio/audio.h"
#include "duality/core/input/input.h"
#include "duality/core/math/scalar/trig.h"
#include "duality/core/random.h"
#include "duality/nodes/3d/skeleton/animation_player.h"
#include "duality/nodes/3d/particles3d.h"
#include "duality/nodes/3d/physics/character_body3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/tree/tween.h"

#include <cstring>
#include <initializer_list>

/// The player: the D-pad walks relative to the camera, B jumps, A held casts fire forwards.
class WizardPlayer : public CharacterBody3D
{
    DL_NODE(WizardPlayer, CharacterBody3D)

public:
    /// The walking speed, in metres per frame (0.035 is 2.1 m/s).
    /// @range 0 0.5 0.005
    fx12 walkSpeed = 0.035;
    /// The walking speed while casting, in metres per frame (0.012 is 0.72 m/s).
    /// @range 0 0.5 0.005
    fx12 castWalkSpeed = 0.012;
    /// How far one cycle of the "Walk" animation carries it, in metres (two steps). The animation plays
    /// faster or slower to match the speed it moves at, so the feet don't slide.
    /// @range 0.1 4 0.05
    fx12 strideLength = 1.0;
    /// How much of the way to the wanted speed it gets each frame: lower is more gradual starts and stops.
    /// @range 0.05 1 0.05
    fx12 grip = 0.25;
    /// The most it turns towards the way it walks each frame, in binary radians (32768 = one turn; 1600 is
    /// 18 degrees): it swings round over a few frames instead of snapping.
    int turnRate = 1600;
    /// How fast it starts upwards when jumping, in metres per frame.
    /// @range 0 0.5 0.005
    fx12 jumpSpeed = 0.088;
    /// What each frame takes off the upward speed while rising, in metres per frame per frame. With
    /// `jumpSpeed` it sets the jump's height (jumpSpeed squared over twice this, 0.65 m, plus about 3 cm from `hangSpeed`).
    /// @range 0 0.05 0.0005
    fx12 gravity = 0.006;
    /// The same while falling: more than `gravity`, so it comes down faster than it went up and the
    /// jump feels light rather than floaty.
    /// @range 0 0.05 0.0005
    fx12 fallGravity = 0.0096;
    /// Below this vertical speed (either way, in metres per frame) gravity is halved: a short hang at
    /// the top of the jump. 0: none.
    /// @range 0 0.1 0.005
    fx12 hangSpeed = 0.02;
    /// Frames after walking off an edge in which B still jumps.
    /// @range 0 20 1
    int coyoteFrames = 6;
    /// Frames before landing in which a press of B is kept and jumps on landing.
    /// @range 0 20 1
    int jumpBufferFrames = 6;
    /// How far the fire reaches, in metres.
    /// @range 0 8 0.1
    fx12 fireReach = 2.5;
    /// The camera rig: the D-pad's directions turn with it.
    NodeRef<Node3D> cameraRig;
    /// The fire, sprayed along this node's forward (-z) while A is held.
    NodeRef<Particles3D> fire;
    /// The model's AnimationPlayer, the whole body: "Rise" going up and "Fall" coming down, "Land" after a
    /// landing, "Walk" moving, else "Idle" ("Cast" standing while casting, for the braced legs). None: no
    /// animation.
    NodeRef<AnimationPlayer> player;
    /// A second AnimationPlayer with a bone mask (the spine up): "CastStart" once when A is pressed (the
    /// staff swung up and thrust out), then "Cast" while it is held, faded out when A is let go.
    NodeRef<AnimationPlayer> upperBody;
    /// The model, squashed on landing and stretched on take-off.
    NodeRef<Node3D> model;
    /// Dust from the feet, emitting while it runs on the ground.
    NodeRef<Particles3D> dust;
    /// A one-shot puff of dust where it lands.
    NodeRef<Particles3D> landPuff;

    void ready() override
    {
        start = position;
        if (model)
            modelScale = model->scale;
        if (upperBody)
            upperBody->markerReached.connect<&WizardPlayer::onMarker>(this);
    }

    /// The wind-up's "Fire" marker: the thrust is coming forwards, the fire starts.
    void onMarker(AnimationPlayer &, const char *marker)
    {
        if (std::strcmp(marker, "Fire") == 0 && input::held("cast"))
            fireLit = true;
    }

    void process() override
    {
        const bool wasOnFloor = onFloor;
        const fx12 fallSpeed = -velocity.y;
        walk();
        onFloor = isOnFloor();
        if (onFloor && !wasOnFloor)
            land(fallSpeed);
        feet();
        animate();
        cast();
        if (position.y < -10) // fell off the island: back to the start
        {
            position = start;
            velocity = {};
        }
    }

private:
    Vector3 start;
    Vector3 modelScale{1, 1, 1};
    bool onFloor = false;
    bool moving = false;
    bool fireLit = false;   // A held and the wind-up's "Fire" marker passed
    bool rising = false;    // jumped and still going up with B held
    int sinceFloor = 0;     // frames since it last stood on the floor
    int sinceJumpPress = 99; // frames since B was pressed
    bool landing = false;   // "Land" plays until it ends or the wizard walks
    fx12 walkPhase = 0;     // where the walk animation was last frame, 0 .. 1 of its cycle
    int fireEndsAt = 0;     // audio frame when the fire sound ends
    int fireSound = 0;      // its handle
    Random rng{7};

    void walk()
    {
        // The D-pad in the camera's frame: forwards is -z, right is +x.
        const fx12 right = (input::held("move_right") ? fx12(1) : fx12(0)) - (input::held("move_left") ? fx12(1) : fx12(0));
        const fx12 back = (input::held("move_back") ? fx12(1) : fx12(0)) - (input::held("move_forward") ? fx12(1) : fx12(0));
        // Casting slows it (and turns it slower, to aim the fire), and B doesn't jump.
        const bool casting = input::held("cast") && onFloor;
        fx12 speed = casting ? castWalkSpeed : walkSpeed;
        if (right != 0 && back != 0)
            speed = speed * fx12::fromRaw(2896); // 1 / sqrt 2: diagonals no faster
        // Turned by the rig's yaw (a turn about y takes (x, z) to (x cos + z sin, -x sin + z cos)).
        const int yaw = cameraRig ? cameraRig->rotation.y : 0;
        const fx12 c = cosFx(yaw), s = sinFx(yaw);
        const fx12 dx = (right * c + back * s) * speed;
        const fx12 dz = (back * c - right * s) * speed;
        // Ease towards the wanted speed (less grip in the air), so starts and stops aren't instant.
        const fx12 g = isOnFloor() ? grip : grip / 2;
        velocity.x += (dx - velocity.x) * g;
        velocity.z += (dz - velocity.z) * g;
        // Fixed point can leave the easing a raw unit short of zero, which the slope would keep moving: below
        // 1 mm a frame with nothing held, stopped.
        const fx12 still = fx12::fromRaw(4);
        if (dx == 0 && abs(velocity.x) <= still)
            velocity.x = 0;
        if (dz == 0 && abs(velocity.z) <= still)
            velocity.z = 0;
        moving = dx != 0 || dz != 0;
        const bool aiming = casting && moving;
        if (moving) // turn towards the D-pad's way (forwards is (-sin, -cos) of the yaw), the short way
        {
            const fx12 ax = right * c + back * s, az = back * c - right * s; // the D-pad's way, unscaled
            const int wanted = atan2Fx(-ax, -az);
            const int rate = aiming ? turnRate / 4 : turnRate;
            int turn = ((wanted - rotation.y + 16384) & 0x7FFF) - 16384;
            turn = turn > rate ? rate : turn < -rate ? -rate : turn;
            rotation.y = (rotation.y + turn) & 0x7FFF;
        }

        // Jumping, forgiving: B counts for jumpBufferFrames before landing, and the floor for coyoteFrames
        // after leaving it. Letting go of B while rising cuts the jump short.
        sinceFloor = isOnFloor() ? 0 : sinceFloor + 1;
        sinceJumpPress = input::pressed("jump") && !casting ? 0 : sinceJumpPress + 1;
        if (sinceJumpPress <= jumpBufferFrames && sinceFloor <= coyoteFrames && !rising)
        {
            velocity.y = jumpSpeed;
            rising = true;
            sinceJumpPress = 99;
            sinceFloor = 99;
            takeOff();
        }
        else if (isOnFloor() && !rising)
            velocity.y = -gravity;
        else // in the air: heavier coming down, lighter near the top
        {
            const fx12 g = velocity.y > 0 ? gravity : fallGravity;
            velocity.y -= abs(velocity.y) < hangSpeed ? g / 2 : g;
        }
        if (rising && (velocity.y <= 0 || !input::held("jump")))
        {
            if (velocity.y > 0) // let go early: a lower jump
                velocity.y = velocity.y / 2;
            rising = false;
        }
        moveAndSlide();
    }

    void takeOff()
    {
        audio::play("jump", fx12::fromRaw(2867)); // 0.7
        squash(fx12::fromRaw(3480), fx12::fromRaw(4997)); // narrower 0.85, taller 1.22
    }

    void land(fx12 fallSpeed)
    {
        // Harder landings are louder and squash more.
        const fx12 hard = fallSpeed > fx12::fromRaw(410) ? fx12(1) : fallSpeed * 10; // full at 0.1 m/frame
        audio::play("land", fx12::fromRaw(1229) + hard * fx12::fromRaw(2458)); // 0.3 .. 0.9
        if (landPuff)
            landPuff->restart();
        // A crouch on a real fall, not stepping down off a stone (about 0.15 m of drop or more).
        landing = fallSpeed > fx12::fromRaw(164); // 0.04 m a frame
        squash(fx12(1) + hard / 4, fx12(1) - hard / 4);
    }

    /// Scales the model to `wide` across and `tall` up, then eases it back.
    void squash(fx12 wide, fx12 tall)
    {
        if (!model)
            return;
        const Vector3 shaped{modelScale.x * wide, modelScale.y * tall, modelScale.z * wide};
        model->scale = shaped;
        createTween().tweenProperty(*model, "scale", modelScale, 10).setTrans(Trans::Back).setEase(Ease::Out);
    }

    void feet()
    {
        const bool running = onFloor && moving;
        if (dust)
            dust->emitting = running;
        if (!player)
            return;
        // The walk plays at the speed it moves: strideLength metres a cycle. Other animations as made.
        const fx12 speed = Vector3{velocity.x, 0, velocity.z}.length() * 60; // metres a second
        const bool walking = std::strcmp(player->currentAnimation(), "Walk") == 0;
        player->speedScale = walking ? (speed / strideLength < fx12::fromRaw(2458) ? fx12::fromRaw(2458) : speed / strideLength)
                                     : fx12(1); // at least 0.6, so slowing to a stop isn't slow motion
        if (!walking || !running)
        {
            walkPhase = 0;
            return;
        }
        // A footstep as each foot comes down: in wizard_blender.py's walk the left foot is furthest forward
        // a quarter of the way through the cycle, the right three quarters.
        const fx12 length = player->currentAnimationLength();
        const fx12 phase = length > 0 ? player->currentAnimationPosition() / length : fx12(0);
        for (const fx12 strike : {fx12::fromRaw(1024), fx12::fromRaw(3072)})
        {
            const bool crossed = walkPhase <= phase ? walkPhase < strike && strike <= phase
                                                    : walkPhase < strike || strike <= phase; // wrapped round
            if (crossed)
                audio::play("step", fx12::fromRaw(2048), rng.fx(fx12::fromRaw(3686), fx12::fromRaw(4506))); // 0.9 .. 1.1
        }
        walkPhase = phase;
    }

    void animate()
    {
        if (!player)
            return;
        const bool casting = input::held("cast");
        // In the air only after a few frames off the floor (or a jump), so bumps and steps down don't
        // flicker the air poses.
        const bool airborne = !onFloor && (rising || sinceFloor > 3);
        const char *current = player->currentAnimation();
        if (landing && (airborne || moving || std::strcmp(current, "Land") == 0 && !player->isPlaying()))
            landing = false; // the crouch ended, or walking or jumping cut it short
        const char *wanted = airborne ? (velocity.y > 0 ? "Rise" : "Fall")
                           : landing  ? "Land"
                           : moving   ? "Walk"
                           : casting  ? "Cast"
                                      : "Idle";
        if (std::strcmp(current, wanted) != 0)
        {
            // The top of the jump blends slowly (the pose turns over as it hangs); the landing snaps in.
            const fx12 blend = std::strcmp(wanted, "Fall") == 0 ? fx12::fromRaw(1229) // 0.3 s
                             : std::strcmp(wanted, "Land") == 0 ? fx12::fromRaw(205)  // 0.05 s
                                                                : fx12::fromRaw(614); // 0.15 s
            player->play(wanted, blend);
        }
        if (!upperBody)
            return;
        if (input::pressed("cast"))
        {
            upperBody->play("CastStart", 0.1);
            upperBody->queue("Cast");
        }
        else if (input::released("cast"))
            upperBody->fadeOut(0.15);
    }

    void cast()
    {
        if (input::pressed("cast"))
            audio::play("cast", fx12::fromRaw(3277)); // 0.8
        if (!input::held("cast"))
            fireLit = false;
        const bool casting = fireLit; // the fire comes with the thrust
        if (fire)
            fire->emitting = casting;
        keepFireSound(casting);
        if (!casting)
            return;
        // Brambles within reach, in front (within about 45 degrees of forwards), on the ground plane.
        const fx12 fx = -sinFx(rotation.y), fz = -cosFx(rotation.y);
        tree()->forEachInGroup("burnable", [&](Node &node) {
            Bramble *bramble = node.as<Bramble>();
            if (!bramble)
                return;
            Vector3 to = bramble->globalPosition() - globalPosition();
            to.y = 0;
            const fx12 distance = to.length();
            if (distance > fireReach)
                return;
            if (distance < fx12::fromRaw(2048) || to.x * fx + to.z * fz > distance * fx12::fromRaw(2896))
                bramble->scorch();
        });
    }

    /// Keeps the fire's roar going while casting (restarted as each one ends), and stops it after.
    void keepFireSound(bool casting)
    {
        const int now = int(audio::frame());
        if (!casting)
        {
            if (fireSound)
                audio::stopEffect(fireSound);
            fireSound = 0;
            return;
        }
        if (fireSound && now < fireEndsAt)
            return;
        if (const SoundEntry *roar = audio::find("fire"))
        {
            fireSound = audio::startEffect(*roar, fx12::fromRaw(2867)); // 0.7
            fireEndsAt = now + audio::effectFrames(*roar) - 2;           // a little overlap: no gap
        }
    }
};
