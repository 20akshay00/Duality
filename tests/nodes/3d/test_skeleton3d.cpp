// Tests for the skeletal animation nodes' timing (3D-14 part 2, docs/learning/3d.html section 5m): an
// AnimationPlayer crossfading between two animations, its signals and advance(), and a
// BoneAttachment3D following a bone. The data is made by hand: a two-bone skeleton whose second
// bone ("Hand") stands still in one animation and a metre along x in the other.

#include "duality/nodes/3d/skeleton/animation_player.h"
#include "duality/nodes/3d/skeleton/bone_attachment3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <cstdlib>

namespace {

constexpr int16_t ONE = 4096;
constexpr int16_t HALF_ROOT = 2896; // sqrt(1/2): a quarter turn's quaternion

constexpr BonePose STILL = {{0, 0, 0}, {0, 0, 0, ONE}};
constexpr BonePose OUT = {{ONE / 2, 0, 0}, {0, HALF_ROOT, 0, HALF_ROOT}}; // stored half size (scaleShift 1): 1 m

const char *const BONE_NAMES[] = {"Root", "Hand"};
const int8_t PARENTS[] = {-1, 0};
const BonePose REST[] = {STILL, STILL};
const SkeletonData SKELETON{"t/Armature", 101, 2, BONE_NAMES, PARENTS, REST, 1};

const BonePose STAY_POSES[] = {STILL, STILL, STILL, STILL};     // two samples
const BonePose REACH_POSES[] = {STILL, OUT, STILL, OUT};         // two samples, both out
const BonePose WAVE_POSES[] = {STILL, STILL, STILL, OUT};        // one second, ends out
const AnimationData STAY{"t/Stay", 102, 101, 2, 2, 15, true, STAY_POSES};
const AnimationData REACH{"t/Reach", 103, 101, 2, 2, 15, true, REACH_POSES};
const AnimationData WAVE{"t/Wave", 104, 101, 2, 2, 1, false, WAVE_POSES};
const AnimationData POSE{"t/Pose", 105, 101, 2, 2, 15, false, REACH_POSES}; // a held pose: 1/15 s, once

bool near(fx12 a, fx12 b, int raw = 8) { return std::abs(a.raw() - b.raw()) <= raw; }

struct Counter : Node
{
    int started = 0, finished = 0;
    void onStarted(AnimationPlayer &) { started++; }
    void onFinished(AnimationPlayer &) { finished++; }
};

// root > Skeleton3D (4 m ahead) > Hand (a BoneAttachment3D) > Tip (a metre further along -z), and
// an AnimationPlayer beside the skeleton.
struct Rig
{
    SkeletonEntry skeletonEntry{SKELETON};
    AnimationEntry stay{STAY}, reach{REACH}, wave{WAVE}, pose{POSE};
    Node root;
    Skeleton3D skeleton;
    BoneAttachment3D hand;
    Node3D tip;
    AnimationPlayer player;
    Counter counter;
    SceneTree tree;

    Rig()
    {
        skeleton.setName("Skeleton3D");
        player.setName("AnimationPlayer");
        skeleton.bones = "t/Armature";
        skeleton.position = {0, 0, -4};
        hand.boneName = "Hand";
        tip.position = {0, 0, -1};
        player.library = "t";
        player.skeleton.setPath("../Skeleton3D");
        root.addChild(player); // before the skeleton: the attachment must still not lag
        root.addChild(skeleton);
        skeleton.addChild(hand);
        hand.addChild(tip);
        player.skeleton.resolve(player);
        player.animationStarted.connect<&Counter::onStarted>(&counter);
        player.animationFinished.connect<&Counter::onFinished>(&counter);
        tree.setRoot(root);
        tree.propagate();
    }
    fx12 handX() const { return skeleton.boneTransform(1).origin.x; }
};

} // namespace

TEST(animation_player_crossfades_with_the_old_one_running)
{
    Rig rig;
    rig.player.play("Stay");
    CHECK(rig.counter.started == 1 && rig.handX() == 0);
    rig.player.play("Stay"); // already playing: carries on, no new start
    CHECK(rig.counter.started == 1);

    rig.player.play("Reach", 1); // over one second
    CHECK(rig.counter.started == 2 && rig.handX() == 0); // all the old one at first
    for (int frame = 0; frame < 30; frame++)
        rig.tree.process();
    CHECK(near(rig.handX(), 0.5)); // half way, in a straight line
    for (int frame = 0; frame < 30; frame++)
        rig.tree.process();
    CHECK(near(rig.handX(), 1, 0)); // done: all the new one
    CHECK(std::string(rig.player.currentAnimation()) == "Reach");

    // Without a time, defaultBlendTime (0: at once).
    rig.player.play("Stay");
    CHECK(rig.handX() == 0);
    rig.player.defaultBlendTime = 0.5;
    rig.player.play("Reach");
    for (int frame = 0; frame < 15; frame++)
        rig.tree.process();
    CHECK(near(rig.handX(), 0.5));
}

TEST(animation_player_blend_outlasts_a_short_animation_that_ends)
{
    // A one-pose animation played once (a jump's "Fall") ends after a few frames; the crossfade into it
    // must still run its whole time, holding the ended pose, not freeze where the animation ended.
    Rig rig;
    rig.player.play("Stay");
    rig.player.play("Pose", 1);
    for (int frame = 0; frame < 30; frame++)
        rig.tree.process();
    CHECK(!rig.player.isPlaying() && rig.counter.finished == 1);
    CHECK(near(rig.handX(), 0.5));
    for (int frame = 0; frame < 30; frame++)
        rig.tree.process();
    CHECK(near(rig.handX(), 1, 0));

    // Paused during a fade, the fade waits too.
    rig.player.play("Stay");
    rig.player.play("Reach", 1);
    for (int frame = 0; frame < 15; frame++)
        rig.tree.process();
    rig.player.pause();
    for (int frame = 0; frame < 30; frame++)
        rig.tree.process();
    CHECK(near(rig.handX(), 0.25));
}

TEST(animation_player_signals_and_advance)
{
    Rig rig;
    rig.player.play("Wave"); // one second, doesn't loop
    CHECK(rig.counter.started == 1 && rig.player.currentAnimationLength() == 1);
    rig.player.pause();
    rig.player.advance(0.5); // paused, stepped by hand
    CHECK(rig.player.currentAnimationPosition() == 0.5 && near(rig.handX(), 0.5));
    rig.player.play(); // resumes: no new start
    CHECK(rig.counter.started == 1);
    rig.player.speedScale = 2;
    rig.player.advance(0.25); // twice as fast: to its end
    CHECK(!rig.player.isPlaying() && rig.counter.finished == 1 && near(rig.handX(), 1, 0));
    rig.player.play(); // finished: from the start again
    CHECK(rig.counter.started == 2 && rig.player.currentAnimationPosition() == 0);
    rig.player.stop();
    rig.player.play();
    CHECK(rig.counter.started == 3);
}

TEST(bone_attachment_follows_its_bone_in_the_same_frame)
{
    Rig rig;
    // At rest the hand is at the skeleton's origin.
    CHECK(rig.hand.globalPosition() == (Vector3{0, 0, -4}));
    rig.player.play("Reach");
    rig.tree.process(); // a frame: the player runs, then the transform pass places the hand
    rig.tree.propagate();
    CHECK(near(rig.hand.globalPosition().x, 1, 0) && rig.hand.globalPosition().z == -4);
    CHECK(near(rig.hand.position.x, 1, 0));                         // its own fields show the bone's
    CHECK(std::abs(rig.hand.rotation.y - 8192) <= 16);               // a quarter turn about y
    // The hand turned a quarter left: its child, a metre along its -z, is a metre along the world's -x.
    CHECK(near(rig.tip.globalPosition().x, 0, 16) && near(rig.tip.globalPosition().z, -4, 16));
    CHECK(rig.hand.bone() == 1);
}

// G4: a second, masked player on a three-bone body: Hips (a root) with Spine and Leg below it. The
// base animation lifts the hips a metre and turns them a quarter left; the masked one holds the hips
// still and reaches the spine a metre along x. Re-rooted, the spine reaches along the turned hips:
// a metre along -z, a metre up.
namespace {

constexpr BonePose LIFTED = {{0, ONE / 2, 0}, {0, HALF_ROOT, 0, HALF_ROOT}};  // 1 m up, a quarter turn about y
constexpr BonePose LEG_OUT = {{ONE / 4, 0, 0}, {0, 0, 0, ONE}};                // half a metre along x
constexpr BonePose REACHED = {{ONE / 2, 0, 0}, {0, 0, 0, ONE}};                // a metre along x

const char *const BODY_NAMES[] = {"Spine", "Hips", "Leg"}; // a child before its parent: allowed
const int8_t BODY_PARENTS[] = {1, -1, 1};
const BonePose BODY_REST[] = {STILL, STILL, STILL};
const SkeletonData BODY{"b/Armature", 201, 3, BODY_NAMES, BODY_PARENTS, BODY_REST, 1};
const BonePose WALK_POSES[] = {LIFTED, LIFTED, LEG_OUT};                      // one sample
const BonePose CAST_POSES[] = {STILL, STILL, STILL, REACHED, STILL, STILL, REACHED, STILL, STILL}; // 3 samples
const AnimationMarker CAST_MARKERS[] = {{"Thrust", 1}, {"End", 2}};
const AnimationData BODY_WALK{"b/Walk", 202, 201, 3, 1, 15, true, WALK_POSES};
const AnimationData BODY_CAST{"b/Cast", 203, 201, 3, 3, 2, false, CAST_POSES, CAST_MARKERS, 2}; // 1 s
const AnimationData BODY_HOLD{"b/Hold", 204, 201, 3, 1, 15, true, CAST_POSES + 6};

struct Heard : Node
{
    std::string said; // markers, then "|started", "|finished", in order
    void onMarker(AnimationPlayer &, const char *marker) { said += marker; said += ' '; }
    void onStarted(AnimationPlayer &p) { said += "|started "; said += p.currentAnimation(); said += ' '; }
    void onFinished(AnimationPlayer &) { said += "|finished "; }
};

struct Body
{
    SkeletonEntry skeletonEntry{BODY};
    AnimationEntry walk{BODY_WALK}, cast{BODY_CAST}, hold{BODY_HOLD};
    Node root;
    Skeleton3D skeleton;
    AnimationPlayer legs, arms;
    Heard heard;
    SceneTree tree;

    Body()
    {
        skeleton.setName("Skeleton3D");
        skeleton.bones = "b/Armature";
        for (AnimationPlayer *p : {&legs, &arms})
        {
            p->library = "b";
            p->skeleton.setPath("../Skeleton3D");
            root.addChild(*p);
        }
        arms.boneMask = "Spine";
        root.addChild(skeleton);
        legs.skeleton.resolve(legs);
        arms.skeleton.resolve(arms);
        arms.markerReached.connect<&Heard::onMarker>(&heard);
        arms.animationStarted.connect<&Heard::onStarted>(&heard);
        arms.animationFinished.connect<&Heard::onFinished>(&heard);
        tree.setRoot(root);
        tree.propagate();
    }
    Vector3 at(int bone) const { return skeleton.boneTransform(bone).origin; }
    void frames(int n)
    {
        for (int i = 0; i < n; i++)
            tree.process();
    }
};

bool near3(Vector3 a, Vector3 b, int raw = 16) { return near(a.x, b.x, raw) && near(a.y, b.y, raw) && near(a.z, b.z, raw); }

} // namespace

TEST(masked_player_poses_its_bones_joined_to_the_base)
{
    Body body;
    body.legs.play("Walk");
    CHECK(near3(body.at(0), {0, 1, 0}) && near3(body.at(2), {0.5, 0, 0}));
    body.heard.said.clear();
    body.arms.play("Cast");
    body.frames(31); // past its second sample: the spine a metre along x from the hips, before the turn
    CHECK(near3(body.at(0), {0, 1, -1}));                          // carried by the turned, lifted hips
    CHECK(std::abs(body.skeleton.bonePose(0).rotation[1] - HALF_ROOT) <= 8); // and turned with them
    CHECK(near3(body.at(1), {0, 1, 0}));                           // the hips: the base's
    CHECK(near3(body.at(2), {0.5, 0, 0}));                         // the leg isn't masked

    // Fading out hands the spine back to the base over the blend time.
    body.arms.fadeOut(0.5);
    CHECK(near3(body.at(0), {0, 1, -1}) && std::string(body.arms.currentAnimation()).empty());
    body.frames(15);
    CHECK(body.at(0).z < -0.2 && body.at(0).z > -0.8); // part way
    body.frames(16);
    CHECK(body.skeleton.bonePose(0) == LIFTED);
}

TEST(markers_fire_as_time_passes_them_and_the_queue_follows)
{
    Body body;
    body.arms.play("Cast"); // markers at 0.5 s (Thrust) and its end, 1 s (End)
    body.arms.queue("Hold");
    CHECK(std::string(body.arms.currentAnimation()) == "Cast");
    body.frames(29);
    CHECK(body.heard.said == "|started Cast ");
    body.frames(3);
    CHECK(body.heard.said == "|started Cast Thrust ");
    body.frames(30);
    CHECK(body.heard.said == "|started Cast Thrust End |finished |started Hold ");
    CHECK(std::string(body.arms.currentAnimation()) == "Hold" && body.arms.isPlaying());

    // play() forgets the queue; a queue() with nothing playing plays at once.
    body.arms.play("Cast");
    body.arms.queue("Hold");
    body.arms.play("Cast", 0);
    body.frames(70);
    CHECK(std::string(body.arms.currentAnimation()) == "Cast" && !body.arms.isPlaying());
    body.arms.queue("Hold");
    CHECK(std::string(body.arms.currentAnimation()) == "Hold");
}
